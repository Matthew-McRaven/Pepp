/* Modified for Pepp by Matthew McRaven on 2026-12-22, from example/simple.c of https://github.com/zserge/jsmn at commit
   25647e692c79, under the MIT license in jsmn/jsmn.h. The first version of this file in Pepp's git history is the
   unmodified original.

   - Replaced the #include directives of the standard headers with definitions of strlen and strncmp, included from
     core/crt/libc. Changed the path of jsmn.h to jsmn/jsmn.h.
   - Added members to the JSON text, with escapes, nested arrays and an array of objects.
   - Added a checksum, and record, which updates it from a label and a text. Replaced the calls of printf in the loop
     with calls of record, and removed the calls which print errors.
   - Added MALFORMED, an array of malformed texts.
   - main now counts the tokens before parsing, and parses each text in MALFORMED. The count, the type and size of each
     token, and the result for each malformed text go into the checksum.
   - main takes void, and returns the low 15 bits of the checksum instead of EXIT_SUCCESS.
   - Added a description of the program. */

// Splits JSON text into an array of tokens, finds members by key, and rejects malformed texts.

#include "../../../core/crt/libc/strlen.c"
#include "../../../core/crt/libc/strncmp.c"
#include "jsmn/jsmn.h"

/*
 * A small example of jsmn parsing when JSON structure is known and number of
 * tokens is predictable.
 */

static const char *JSON_STRING =
    "{\"user\": \"johndoe\", \"admin\": false, \"uid\": 1000,\n  "
    "\"groups\": [\"users\", \"wheel\", \"audio\", \"video\"],\n  "
    "\"home\": \"C:\\\\Users\\\\\\u006Aohn\", \"quota\": -12.5e3,\n  "
    "\"grid\": [[1, 2], [3, [4, 5]], []], \"shell\": null,\n  "
    "\"keys\": [{\"id\": 1, \"tag\": \"rsa\", \"used\": true},\n    "
    "{\"id\": 2, \"tag\": \"dsa\", \"used\": false}, {}]}";

static const char *const MALFORMED[] = {
    "{\"user\": [1, 2}", "[\"users\", \"wheel\"", "[\"C:\\Users\"]",
    "[\"\\u00G1\"]",     "[1, 2]]",               "[\"users",
};

static unsigned short checksum;

static void record(const char *label, int length, const char *text) {
  int i;
  for (; *label != '\0'; label++)
    checksum = (unsigned short)(checksum * 31 + *label);
  for (i = 0; i < length; i++)
    checksum = (unsigned short)(checksum * 31 + text[i]);
}

static int jsoneq(const char *json, jsmntok_t *tok, const char *s) {
  if (tok->type == JSMN_STRING && (int)strlen(s) == tok->end - tok->start &&
      strncmp(json + tok->start, s, tok->end - tok->start) == 0) {
    return 0;
  }
  return -1;
}

int main(void) {
  int i;
  int r;
  jsmn_parser p;
  jsmntok_t t[128]; /* We expect no more than 128 tokens */

  jsmn_init(&p);
  checksum = (unsigned short)jsmn_parse(&p, JSON_STRING, strlen(JSON_STRING),
                                        NULL, 0);

  jsmn_init(&p);
  r = jsmn_parse(&p, JSON_STRING, strlen(JSON_STRING), t,
                 sizeof(t) / sizeof(t[0]));
  if (r < 0) {
    return 1;
  }

  /* Assume the top-level element is an object */
  if (r < 1 || t[0].type != JSMN_OBJECT) {
    return 1;
  }

  /* Loop over all keys of the root object */
  for (i = 1; i < r; i++) {
    if (jsoneq(JSON_STRING, &t[i], "user") == 0) {
      /* We may use strndup() to fetch string value */
      record("- User: ", t[i + 1].end - t[i + 1].start,
             JSON_STRING + t[i + 1].start);
      i++;
    } else if (jsoneq(JSON_STRING, &t[i], "admin") == 0) {
      /* We may additionally check if the value is either "true" or "false" */
      record("- Admin: ", t[i + 1].end - t[i + 1].start,
             JSON_STRING + t[i + 1].start);
      i++;
    } else if (jsoneq(JSON_STRING, &t[i], "uid") == 0) {
      /* We may want to do strtol() here to get numeric value */
      record("- UID: ", t[i + 1].end - t[i + 1].start,
             JSON_STRING + t[i + 1].start);
      i++;
    } else if (jsoneq(JSON_STRING, &t[i], "groups") == 0) {
      int j;
      record("- Groups:", 0, NULL);
      if (t[i + 1].type != JSMN_ARRAY) {
        continue; /* We expect groups to be an array of strings */
      }
      for (j = 0; j < t[i + 1].size; j++) {
        jsmntok_t *g = &t[i + j + 2];
        record("  * ", g->end - g->start, JSON_STRING + g->start);
      }
      i += t[i + 1].size + 1;
    } else {
      record("Unexpected key: ", t[i].end - t[i].start,
             JSON_STRING + t[i].start);
    }
  }

  for (i = 0; i < r; i++) {
    checksum = (unsigned short)(checksum * 31 + t[i].type);
    checksum = (unsigned short)(checksum * 31 + t[i].size);
  }

  for (i = 0; i < (int)(sizeof(MALFORMED) / sizeof(MALFORMED[0])); i++) {
    jsmn_init(&p);
    r = jsmn_parse(&p, MALFORMED[i], strlen(MALFORMED[i]), t,
                   sizeof(t) / sizeof(t[0]));
    checksum = (unsigned short)(checksum * 31 + r);
  }

  return checksum & 0x7FFF;
}
