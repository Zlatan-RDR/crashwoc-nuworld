#include "menus/words.h"

#include <stddef.h>

#define NW_WORD_TEXTS(id, ...) { __VA_ARGS__ },
static const char *const nw_words[NW_WORD_COUNT][NW_WORD_LANGUAGES] = { NW_WORDS(NW_WORD_TEXTS) };
#undef NW_WORD_TEXTS

static NwWordTranslate nw_word_tx;

void nw_words_set_translate(NwWordTranslate fn)
{
    nw_word_tx = fn;
}

const char *nw_word_translate(const char *text, const char *en)
{
    if (nw_word_tx && en) {
        const char *tx = nw_word_tx(en);
        if (tx && tx != en) {
            return tx;
        }
    }
    return text;
}

const char *nw_word(NwWord w, int language)
{
    if ((unsigned)w >= NW_WORD_COUNT || (unsigned)language >= NW_WORD_LANGUAGES) {
        return "";
    }
    const char *key = w == NW_WORD_EMPTY ? "CLEAR_BIND" : nw_words[w][0];
    return nw_word_translate(nw_words[w][language], key);
}
