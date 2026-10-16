// Performance harness (Facet --perf <dir>): open, save, rebuild, UI stalls, frame times and memory for small,
// medium and large designs and for 1 / 5 / 20 open designs, against the targets in PERFORMANCE.md.
#pragma once
#include <QString>

class MainWindow;

/** Measures, prints a table against the targets and writes <dir>/perf.json. Returns the number of steps that
    could not be measured (a design that did not build, a timeout); missed targets are reported, not counted. */
int runPerf(MainWindow& w, const QString& dir);
