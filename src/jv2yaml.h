#ifndef JV2YAML_H
#define JV2YAML_H

#include <jv.h>

// let's hope jq never uses the last possible print flag
#define YAMLQ_PRINT_YAML (1 << (sizeof(enum jv_print_flags) * 8 - 1))

void yamlq_dump(jv val, int flags);

#endif /* JV2YAML_H */
