#include <yaml.h>
#include <ctype.h>

#include <jv.h>

static jv parse_scalar(yaml_parser_t *parser, yaml_event_t *event);
static jv parse_sequence(yaml_parser_t *parser, yaml_event_t *event);
static jv parse_mapping(yaml_parser_t *parser, yaml_event_t *event);

static jv parse_any(yaml_parser_t *parser, yaml_event_t *event)
{
    jv val;

    switch (event->type) {
        case YAML_SCALAR_EVENT:
            val = parse_scalar(parser, event);
            yaml_event_delete(event);
            break;

        case YAML_SEQUENCE_START_EVENT:
            yaml_event_delete(event);
            val = parse_sequence(parser, event);
            break;

        case YAML_MAPPING_START_EVENT:
            yaml_event_delete(event);
            val = parse_mapping(parser, event);
            break;

        default:
            val = jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected scalar, sequence or map but got something else"));
            break;
    }

    return val;
}

static jv parse_scalar(yaml_parser_t *, yaml_event_t *event)
{
    if(event->data.scalar.tag != NULL) {
        if(strcmp((const char *) event->data.scalar.tag, "tag:yaml.org,2002:null") == 0)
            return jv_null();

        // TODO: support all other tags and try to parse the value for them
    } else if(event->data.scalar.style == YAML_PLAIN_SCALAR_STYLE) { // according to yaml spec we must evaluate the style, but "true" becoming bool looks counterintuitive
        const char *str_value = (const char *) event->data.scalar.value;

        if(strcmp(str_value, "null") == 0) {
            return jv_null();
        } else if(strcmp(str_value, "true") == 0) {
            return jv_true();
        } else if(strcmp(str_value, "false") == 0) {
            return jv_false();
        } else if(isdigit(str_value[0]) || str_value[0] == '-') {
            jv num = jv_number_with_literal(str_value);

            if(jv_get_kind(num) == JV_KIND_NUMBER)
                return num;
            jv_free(num);
        }
    }

    return jv_string((const char *) event->data.scalar.value);
}

static jv parse_sequence(yaml_parser_t *parser, yaml_event_t *event)
{
    jv arr = jv_array();

    for(;;) {
        if(!yaml_parser_parse(parser, event))
            return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));

        switch (event->type) {
            case YAML_SCALAR_EVENT:
            case YAML_SEQUENCE_START_EVENT:
            case YAML_MAPPING_START_EVENT:
                {
                    jv item = parse_any(parser, event);

                    if(!jv_is_valid(item)) {
                        jv_free(arr);
                        return item;
                    }

                    arr = jv_array_append(arr, item);
                }
                break;

            case YAML_SEQUENCE_END_EVENT:
                yaml_event_delete(event);
                return arr;

            default:
                yaml_event_delete(event);
                return jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected scalar, sequence, map or end of sequence but got something else"));
        }
    }
}

jv parse_mapping(yaml_parser_t *parser, yaml_event_t *event)
{
    jv obj = jv_object();
    jv k = jv_null();
    jv v;

    for(;;) {
        if(!yaml_parser_parse(parser, event))
            return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));

        switch (event->type) {
            case YAML_SCALAR_EVENT:
            case YAML_SEQUENCE_START_EVENT:
            case YAML_MAPPING_START_EVENT:
                if(jv_get_kind(k) == JV_KIND_NULL) {
                    k = parse_any(parser, event);

                    if(!jv_is_valid(k)) {
                        jv_free(obj);
                        return(k);
                    }
                } else {
                    v = parse_any(parser, event);

                    if(!jv_is_valid(v)) {
                        jv_free(k);
                        jv_free(obj);
                        return(v);
                    }

                    obj = jv_object_set(obj, k, v);
                    k = jv_null();
                }
                break;

            case YAML_MAPPING_END_EVENT:
                yaml_event_delete(event);
                return obj;

            default:
                yaml_event_delete(event);
                return jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected scalar, sequence, map or end of mapping but got something else"));
        }
    }
}

static jv parse_document(yaml_parser_t *parser, yaml_event_t *event)
{
    if(!yaml_parser_parse(parser, event))
        return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));

    jv docroot = parse_any(parser, event);

    if(!jv_is_valid(docroot))
        return docroot;

    if(!yaml_parser_parse(parser, event)) {
        jv_free(docroot);
        return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));
    }

    yaml_event_type_t event_type = event->type;
    yaml_event_delete(event);

    if(event_type != YAML_DOCUMENT_END_EVENT) {
        jv_free(docroot);
        docroot = jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected end of document but got something else"));
    }

    return docroot;
}

jv yamlstream_init(yaml_parser_t *parser, yaml_event_t *event, FILE *input)
{
    yaml_parser_initialize(parser);

    yaml_parser_set_input_file(parser, input);

    if(!yaml_parser_parse(parser, event))
        return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));

    yaml_event_type_t event_type = event->type;
    yaml_event_delete(event);

    if(event_type != YAML_STREAM_START_EVENT)
        return jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected start of stream but got something else"));

    return jv_true();
}

jv yamlstream_next_doc(yaml_parser_t *parser, yaml_event_t *event)
{
    if(!yaml_parser_parse(parser, event))
        return jv_invalid_with_msg(jv_string_fmt("yaml parser error: %s at %ld", parser->problem, parser->problem_offset));
    yaml_event_type_t event_type = event->type;
    yaml_event_delete(event);

    switch(event_type) {
        case YAML_DOCUMENT_START_EVENT:
            return parse_document(parser, event);

        case YAML_STREAM_END_EVENT:
            return jv_invalid();

        default:
            return jv_invalid_with_msg(jv_string("invalid yaml-parser state: expected document or end of stream but got something else"));
    }
}

void yamlstream_free(yaml_parser_t *parser)
{
    yaml_parser_delete(parser);
}
