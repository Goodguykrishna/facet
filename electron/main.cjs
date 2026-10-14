// Facet desktop shell. Serves the built UI over app:// so workers and wasm load like on the web.
const { app, BrowserWindow, protocol, net, ipcMain, dialog, Menu } = require('electron');
const path = require('node:path');
const fs = require('node:fs/promises');
const { pathToFileURL } = require('node:url');

protocol.registerSchemesAsPrivileged([
  { scheme: 'app', privileges: { standard: true, secure: true, supportFetchAPI: true, corsEnabled: true } },
]);

const DIST = path.join(__dirname, '..', 'dist');
const shotArg = process.argv.find((a) => a.startsWith('--shot'));

function createWindow() {
  const win = new BrowserWindow({
    width: 1600, height: 1000, minWidth: 1000, minHeight: 640,
    backgroundColor: '#1d1d1d', title: 'Facet',
    show: !shotArg,
    webPreferences: { preload: path.join(__dirname, 'preload.cjs'), contextIsolation: true, sandbox: true },
  });
  if (process.env.FACET_DEV) win.loadURL(process.env.FACET_DEV);
  else win.loadURL('app://facet/index.html');

  if (shotArg) {
    // Headless screenshot for automated checks: --shot=/path/out.png
    const out = shotArg.split('=')[1] || path.join(process.cwd(), 'shot.png');
    win.webContents.on('did-finish-load', async () => {
      for (let i = 0; i < 100; i++) {
        if (await win.webContents.executeJavaScript('window.__facetReady === true')) break;
        await new Promise((r) => setTimeout(r, 100));
      }
      await new Promise((r) => setTimeout(r, 400));
      const img = await win.webContents.capturePage();
      await fs.writeFile(out, img.toPNG());
      console.log('shot', out, await win.webContents.executeJavaScript('JSON.stringify(window.__facetStats)'));
      app.quit();
    });
  }
}

app.whenReady().then(() => {
  protocol.handle('app', (req) => {
    const rel = decodeURIComponent(new URL(req.url).pathname);
    const file = path.normalize(path.join(DIST, rel));
    if (!file.startsWith(DIST)) return new Response('forbidden', { status: 403 });
    return net.fetch(pathToFileURL(file).toString());
  });

  ipcMain.handle('save-file', async (_e, { name, data, filters }) => {
    const { canceled, filePath } = await dialog.showSaveDialog({ defaultPath: name, filters });
    if (canceled || !filePath) return null;
    await fs.writeFile(filePath, Buffer.from(data));
    return filePath;
  });
  ipcMain.handle('open-file', async (_e, { filters }) => {
    const { canceled, filePaths } = await dialog.showOpenDialog({ properties: ['openFile'], filters });
    if (canceled || !filePaths[0]) return null;
    return { path: filePaths[0], text: await fs.readFile(filePaths[0], 'utf8') };
  });

  if (process.platform === 'darwin') Menu.setApplicationMenu(Menu.buildFromTemplate([{ role: 'appMenu' }, { role: 'editMenu' }, { role: 'windowMenu' }]));
  else Menu.setApplicationMenu(null); // in-app menu bar is used on Windows
  createWindow();
  app.on('activate', () => BrowserWindow.getAllWindows().length || createWindow());
});

app.on('window-all-closed', () => process.platform !== 'darwin' && app.quit());
