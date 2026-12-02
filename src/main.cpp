#include "analyzer.h"
#include "options.h"

int main(int argc, char** argv) {
    Options opt;
    if (!parseOptions(argc, argv, opt)) return 1;

    AnalysisResult res;
    if (!runAnalysis(opt, res)) return 1;
    return 0;
}
