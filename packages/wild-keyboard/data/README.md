# Keyboard word lists

`LANG.words` is one word per line with how often it is used
(`word<tab>count`, most used first); `LANG.pairs` says which words follow
which (`previous<tab>next<tab>count`, previous in lower case, `<s>` for the
start of a sentence). The keyboard loads the list for the phone's language
(`en-GB` for any English without its own list); other languages learn the
user's words only, until they get a list.

They are made by `build-dictionary.py` from:

| Source | What it gives | Licence |
|--------|---------------|---------|
| [FrequencyWords](https://github.com/hermitdave/FrequencyWords), `content/2018/en/en_50k.txt` (OpenSubtitles 2018) | How often each word is used in everyday speech | CC BY-SA 4.0 |
| [Tatoeba](https://tatoeba.org) English sentences (`eng_sentences.tsv.bz2`) | Contractions such as "don't" and "I'm", which FrequencyWords splits, the usual capitals ("I", "London"), and word pairs | CC BY 2.0 FR |
| Debian `wbritish` / `wamerican` | Which spellings belong to the language: `en-GB` keeps "colour", `en-US` "color" | SCOWL licence, permissive (see the packages) |

The lists inherit CC BY-SA 4.0 from FrequencyWords. To rebuild them:

```sh
python3 build-dictionary.py --frequencies en_50k.txt --sentences eng_sentences.tsv.bz2 \
    --wordlist /usr/share/dict/british-english --out en-GB
python3 build-dictionary.py --frequencies en_50k.txt --sentences eng_sentences.tsv.bz2 \
    --wordlist /usr/share/dict/american-english --out en-US
```

`blocked.txt` lists words that are known (so never corrected away) but
never offered as a suggestion or a correction.
