#ifndef YAMLQ_INPUT_H
#define YAMLQ_INPUT_H

#include <jq.h>

typedef struct yamlq_util_input_state yamlq_util_input_state;

extern yamlq_util_input_state *yamlq_util_input_init(jq_util_msg_cb err_cb, void *err_cb_data);
extern void yamlq_util_input_set_parser(yamlq_util_input_state *state, jv_parser *parser, int slurp);
extern void yamlq_util_input_free(yamlq_util_input_state **state_in);
extern void yamlq_util_input_add_input(yamlq_util_input_state *state, const char *fname);
extern int yamlq_util_input_errors(yamlq_util_input_state *);
extern jv yamlq_util_input_next_input(yamlq_util_input_state *state);

#endif /* YAMLQ_INPUT_H */
