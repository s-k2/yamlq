#ifndef YAML2JV_H
#define YAML2JV_H

#include <jv.h>
#include <yaml.h>

extern jv yamlstream_init(yaml_parser_t *parser, yaml_event_t *event, FILE *input);
extern jv yamlstream_next_doc(yaml_parser_t *parser, yaml_event_t *event);
extern void yamlstream_free(yaml_parser_t *parser);

#endif /* YAML2JV_H */
