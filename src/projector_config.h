#ifndef TOOLBOX_PROJECTOR_CONFIG_H
#define TOOLBOX_PROJECTOR_CONFIG_H

#include "projector_policy.h"
#include "repair.h"

typedef enum PrjConfigLoadResult {
    PRJ_CONFIG_LOAD_OK = 1,
    PRJ_CONFIG_LOAD_MISSING = 0,
    PRJ_CONFIG_LOAD_FAILED = -1
} PrjConfigLoadResult;

PrjConfigLoadResult projector_config_load(PrjConfig *config,
                                          RepairContext *log);

#endif
