#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
    pluginInstance = p;
    p->addModel(modelFilterdirk);
    p->addModel(modelFilterdirkBands);
    p->addModel(modelFilterdirkSeq);
    p->addModel(modelFilterdirkPan);
    p->addModel(modelFilterdirkMod);
    p->addModel(modelFilterdirkIO);
    p->addModel(modelWeft);
}
