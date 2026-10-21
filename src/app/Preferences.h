// Settings (Preferences): only settings that change something. Stored in QSettings under "prefs/".
#pragma once
#include <QDialog>
#include <QString>
#include <string>

namespace prefs {
/** Appearance: "system" (follows macOS / Windows), "dark" or "light". */
QString appearance();
/** Facet's stylesheet is written dark; the light look maps its greys and keeps the accents. Applies to the whole app. */
void setBaseStyle(const QString& darkCss);
void applyTheme();
bool lightTheme();
/** Menu shortcuts the user changed: key "keys/<command>" = portable key text ("" = none). */
void applyKeys(QWidget* window);
QString actionName(const class QAction* a);
int autosaveMinutes();                         // crash-recovery autosave interval
QString defaultRegion();                       // finger-size system for new Ring Rails ("us", "uk", …)
QString defaultMetal();                        // metal for new parts ("au18y", …)
bool startFolded();                            // command row folded at start
QString currency();                            // symbol shown with estimated values
double metalPricePerGram(const std::string& metalKey);  // 0 = not set
double stonePricePerCarat(const std::string& stoneKey);
bool hasPrices();
/** "₹ 12,345" (or empty when no price is set). */
QString money(double value);
}  // namespace prefs

class PreferencesDialog : public QDialog {
  Q_OBJECT
 public:
  /** tab: open on this page ("General", "Display", "Prices", "Keys"). */
  explicit PreferencesDialog(QWidget* parent = nullptr, const QString& tab = {});
 signals:
  void applied();  // settings were saved: windows refresh what depends on them
};
