#include "input.h"

#include <errno.h>
#include <stdlib.h>
#include <jq.h>
#include <yaml.h>

#include "yaml2jv.h"

struct yamlq_util_input_state
{
    jq_util_msg_cb err_cb;
    void *err_cb_data;
    int failures;

    char **files;
    size_t nfiles;
    size_t curr_idx;
    FILE *current_input;

    jv (*input_parser) (yamlq_util_input_state *state);

    yaml_parser_t parser;
    yaml_event_t event;
};

static void fprinter(void *data, const char *fname) {
    fprintf((FILE *)data, "yamlq: error: Could not open file %s: %s\n", fname, strerror(errno));
}

yamlq_util_input_state *yamlq_util_input_init(jq_util_msg_cb err_cb, void *err_cb_data)
{
    if(err_cb == NULL) {
        err_cb = fprinter;
        err_cb_data = stderr;
    }

    yamlq_util_input_state *new_state = calloc(1, sizeof(*new_state));
    new_state->err_cb = err_cb;
    new_state->err_cb_data = err_cb_data;

    return new_state;
}

static jv open_next_yaml_stream(yamlq_util_input_state *state)
{
    const char *filename = state->files[state->curr_idx];

    if(strcmp(filename, "-") == 0) {
        state->current_input = stdin;
    } else {
        state->current_input = fopen(filename, "r");
        if(state->current_input == NULL) {
            state->err_cb(state->err_cb_data, filename);
            state->failures++;
            return jv_invalid();
        }
    }

    yamlstream_free(&state->parser);
    return yamlstream_init(&state->parser, &state->event, state->current_input);
}

static void close_current_stream(yamlq_util_input_state *state)
{
    yaml_parser_delete(&state->parser);

    if(state->current_input != NULL && state->current_input != stdin)
        fclose(state->current_input);
    state->current_input = NULL;
    state->curr_idx++;
}

static jv yamlparse_next_doc_only(yamlq_util_input_state *state)
{
    jv doc = jv_invalid();

    while(!jv_is_valid(doc) && state->curr_idx < state->nfiles) {
        if(state->current_input == NULL) {
            jv res = open_next_yaml_stream(state);

            if(!jv_is_valid(res))
                return res;
        }

        doc = yamlstream_next_doc(&state->parser, &state->event);
        if(!jv_is_valid(doc)) {
            close_current_stream(state);

            if(jv_invalid_has_msg(jv_copy(doc)))
                return(doc);
        }
    }

    return doc;
}


static jv yamlparse_all_into_array(yamlq_util_input_state *state)
{
    if(state->curr_idx >= state->nfiles)
        return jv_invalid();

    jv all = jv_array();

    for(;;) {
        jv doc = yamlparse_next_doc_only(state);

        if(!jv_is_valid(doc)) {
            if(jv_invalid_has_msg(jv_copy(doc))) {
                jv_free(all);
                return doc;
            }

            jv_free(doc);
            return all;
        }

        all = jv_array_append(all, doc);
    }
}

static jv rawparse_next_line_in_input(yamlq_util_input_state *state)
{
    jv line = jv_string("");
    char buffer[4096];

    for(;;) {
        char *ret = fgets(buffer, sizeof(buffer), state->current_input);

        if(ret == NULL && feof(state->current_input)) {
            if(jv_string_length_bytes(jv_copy(line)) > 0)
                return line;

            jv_free(line);
            return jv_invalid();
        } else if(ret == NULL) {
            return jv_invalid_with_msg(jv_string_fmt("could not read %s: %s", state->files[state->curr_idx], strerror(errno)));
        }

        size_t len = strlen(buffer);
        size_t bytes_to_append = len;

        if(len > 0 && buffer[len - 1] == '\n')
            bytes_to_append--;
        // TODO: remove CR as well?

        line = jv_string_append_buf(line, buffer, bytes_to_append);
        if(bytes_to_append < len)
            return line;
    }
}

static jv rawparse_next_line(yamlq_util_input_state *state)
{
    while(state->curr_idx < state->nfiles) {
        if(state->current_input == NULL) {
            const char *filename = state->files[state->curr_idx];

            if(strcmp(filename, "-") == 0) {
                state->current_input = stdin;
            } else {
                state->current_input = fopen(filename, "r");
                if(state->current_input == NULL) {
                    state->err_cb(state->err_cb_data, filename);
                    state->failures++;
                    return jv_invalid();
                }
            }
        }

        jv line = rawparse_next_line_in_input(state);

        if(jv_is_valid(line))
            return line;

        if(state->current_input != NULL && state->current_input != stdin)
            fclose(state->current_input);
        state->current_input = NULL;
        state->curr_idx++;

        if(jv_invalid_has_msg(jv_copy(line)))
            return line;
    }

    return jv_invalid();
}

static jv rawparse_all_into_string(yamlq_util_input_state *state)
{
    jv all = jv_invalid();

    while(state->curr_idx < state->nfiles) {
        if(state->current_input == NULL) {
            const char *filename = state->files[state->curr_idx];

            if(strcmp(filename, "-") == 0) {
                state->current_input = stdin;
            } else {
                state->current_input = fopen(filename, "r");
                if(state->current_input == NULL) {
                    state->err_cb(state->err_cb_data, filename);
                    state->failures++;
                    jv_free(all);
                    return jv_invalid();
                }
            }
        }

        char buffer[4096];
        size_t len = fread(buffer, 1, sizeof(buffer), state->current_input);
        if(len > 0) {
            if(!jv_is_valid(all)) {
                jv_free(all);
                all = jv_string_sized(buffer, len);
            } else {
                all = jv_string_append_buf(all, buffer, len);
            }
        }

        if(feof(state->current_input)) {
            if(state->current_input != NULL && state->current_input != stdin)
                fclose(state->current_input);
            state->current_input = NULL;
            state->curr_idx++;
        }
    }

    return all;
}

jv yamlq_util_input_next_input(yamlq_util_input_state *state)
{
    return state->input_parser(state);
}

void yamlq_util_input_set_parser(yamlq_util_input_state *state, jv_parser *parser, int slurp)
{
    if(parser != NULL && !slurp)
        state->input_parser = yamlparse_next_doc_only;
    else if(parser != NULL && slurp)
        state->input_parser = yamlparse_all_into_array;
    else if(parser == NULL && !slurp)
        state->input_parser = rawparse_next_line;
    else
        state->input_parser = rawparse_all_into_string;

    if(parser != NULL)
        jv_parser_free(parser);
}

void yamlq_util_input_free(yamlq_util_input_state **state_in)
{
    yamlq_util_input_state *state = *state_in;
    if(state == NULL)
        return;

    for(size_t i = 0; i < state->nfiles; i++)
        free(state->files[i]);
    free(state->files);
    yaml_event_delete(&state->event);
    yaml_parser_delete(&state->parser);
    free(state);

    *state_in = NULL;
}

void yamlq_util_input_add_input(yamlq_util_input_state *state, const char *fname)
{
    state->files = realloc(state->files, (state->nfiles + 1) * sizeof(state->files[0]));
    state->files[state->nfiles++] = strdup(fname);
}

int yamlq_util_input_errors(yamlq_util_input_state *state)
{
    return state->failures;
}
