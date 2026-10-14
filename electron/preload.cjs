const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('facet', {
  saveFile: (name, data, filters) => ipcRenderer.invoke('save-file', { name, data, filters }),
  openFile: (filters) => ipcRenderer.invoke('open-file', { filters }),
  platform: process.platform,
});
