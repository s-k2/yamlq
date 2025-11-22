#include "jv2yaml.h"

#include <jv.h>
#include <yaml.h>

static int emit_obj(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys);
static int emit_array(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys);
static int emit_string(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys);
static int emit_jsondump(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys);

static int emit_jv(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys)
{
    switch(jv_get_kind(val)) {
        case JV_KIND_OBJECT:
            return emit_obj(val, emitter, event, sort_keys);
        case JV_KIND_ARRAY:
            return emit_array(val, emitter, event, sort_keys);
        case JV_KIND_STRING:
            return emit_string(val, emitter, event, sort_keys);
        case JV_KIND_NULL:
        case JV_KIND_TRUE:
        case JV_KIND_FALSE:
        case JV_KIND_NUMBER:
            return emit_jsondump(val, emitter, event, sort_keys);
        case JV_KIND_INVALID:
            return 0;
    }

    return 0;
}

static int emit_obj(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys)
{
    yaml_mapping_start_event_initialize(event, NULL, (yaml_char_t *) YAML_MAP_TAG, 1, YAML_ANY_MAPPING_STYLE);
    if(!yaml_emitter_emit(emitter, event))
        return 0;

    jv keys = sort_keys ? jv_keys(jv_copy(val)) : jv_keys_unsorted(jv_copy(val));

    jv_array_foreach(keys, i, k) {
        int ret = emit_jv(k, emitter, event, sort_keys);

        if(!ret) {
            jv_free(k);
            jv_free(keys);
            return 0;
        }

        jv v = jv_object_get(jv_copy(val), jv_copy(k));
        ret = emit_jv(v, emitter, event, sort_keys);

        jv_free(k);
        jv_free(v);

        if(!ret)
            return 0;
    }
    jv_free(keys);

    yaml_mapping_end_event_initialize(event);
    if(!yaml_emitter_emit(emitter, event))
        return 0;

    return 1;
}

static int emit_array(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int sort_keys)
{
    yaml_sequence_start_event_initialize(event, NULL, (yaml_char_t *) YAML_SEQ_TAG, 1, YAML_ANY_SEQUENCE_STYLE);
    if(!yaml_emitter_emit(emitter, event))
        return 0;

    jv_array_foreach(val, i, item) {
        int ret = emit_jv(item, emitter, event, sort_keys);
        jv_free(item);

        if(!ret)
            return 0;
    }

    yaml_sequence_end_event_initialize(event);
    if(!yaml_emitter_emit(emitter, event))
        return 0;

    return 1;
}

static int emit_string(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int)
{
    const char *cstr = jv_string_value(val);
    size_t len = jv_string_length_bytes(jv_copy(val));

    yaml_scalar_style_t style = memchr(cstr, '\n', len) == NULL ? YAML_ANY_SCALAR_STYLE : YAML_LITERAL_SCALAR_STYLE;
    yaml_scalar_event_initialize(event, NULL, (yaml_char_t *) YAML_STR_TAG, (yaml_char_t *) cstr, len, 1, 1, style);

    if(!yaml_emitter_emit(emitter, event))
        return 0;

    return 1;
}

static int emit_jsondump(jv val, yaml_emitter_t *emitter, yaml_event_t *event, int)
{
    jv as_str = jv_dump_string(jv_copy(val), 0);
    yaml_scalar_event_initialize(event, NULL, (yaml_char_t *) YAML_STR_TAG,
            (yaml_char_t *) jv_string_value(as_str), jv_string_length_bytes(jv_copy(as_str)), 1, 1, YAML_PLAIN_SCALAR_STYLE);
    jv_free(as_str);

    if(!yaml_emitter_emit(emitter, event))
        return 0;

    return 1;
}

static void yamldump(jv val, int flags)
{
    yaml_emitter_t emitter;
    yaml_event_t event;

    yaml_emitter_initialize(&emitter);

    // be aware that libyaml wouldn't print non-ascii by default, we enable it only if JV_PRINT_ASCII is not set
    if((flags & JV_PRINT_ASCII) == 0)
        yaml_emitter_set_unicode(&emitter, 1);

    int nindent = (flags & (JV_PRINT_SPACE0 | JV_PRINT_SPACE1 | JV_PRINT_SPACE2)) >> 8;
    yaml_emitter_set_indent(&emitter, nindent);

    // users should be used to long lines in jsons, thus with yaml we do the same
    yaml_emitter_set_width(&emitter, -1);

    yaml_emitter_set_output_file(&emitter, stdout);

    yaml_stream_start_event_initialize(&event, YAML_UTF8_ENCODING);
    if(!yaml_emitter_emit(&emitter, &event))
        goto end;

    yaml_document_start_event_initialize(&event, NULL, NULL, NULL, 0);
    if(!yaml_emitter_emit(&emitter, &event))
        goto end;

    int sort_keys = flags & JV_PRINT_SORTED ? 1 : 0;
    if(!emit_jv(val, &emitter, &event, sort_keys))
        goto end;

    yaml_document_end_event_initialize(&event, 1);
    if(!yaml_emitter_emit(&emitter, &event))
        goto end;

    yaml_stream_end_event_initialize(&event);
    if(!yaml_emitter_emit(&emitter, &event))
        goto end;

end:
    yaml_emitter_delete(&emitter);

    jv_free(val);
}

void yamlq_dump(jv val, int flags)
{
    if(flags & YAMLQ_PRINT_YAML)
        yamldump(val, flags);
    else
        jv_dump(val, flags);
}
