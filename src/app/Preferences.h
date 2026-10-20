// Settings (Preferences): only settings that change something. Stored in QSettings under "prefs/".
#pragma once
#include <QDialog>
#include <QString>
#include <string>

namespace prefs {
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
  explicit PreferencesDialog(QWidget* parent = nullptr);
 signals:
  void applied();  // settings were saved: windows refresh what depends on them
};
