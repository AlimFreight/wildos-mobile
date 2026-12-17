#!/usr/bin/env python3
"""Builds the keyboard's word lists from open data. Run by hand when the
sources change; the output is committed, so package builds need no network.

  build-dictionary.py --frequencies en_50k.txt --sentences eng_sentences.tsv.bz2 \
      --wordlist /usr/share/dict/british-english --out en-GB

Sources (see README.md in this directory for licences):
  frequencies  FrequencyWords, OpenSubtitles 2018 (word<space>count, lower case)
  sentences    Tatoeba English sentences (id<tab>lang<tab>text)
  wordlist     Debian's wbritish or wamerican, which decides spelling

Writes OUT.words ("word<tab>count", most frequent first) and OUT.pairs
("previous<tab>next<tab>count"; previous is lower case, "<s>" starts a
sentence).
"""
import argparse
import bz2
import collections
import re

WORD = re.compile(r"[A-Za-z]+(?:'[A-Za-z]+)*")
SENTENCE_END = re.compile(r"[.!?]$")

# Pieces FrequencyWords' tokeniser cut from contractions ("don't" became
# "don" and "t"); their counts there are mostly those contractions.
FRAGMENTS = {"don", "isn", "doesn", "didn", "won", "wouldn", "couldn", "shouldn", "aren",
             "wasn", "weren", "haven", "hasn", "hadn", "ain", "mustn", "needn",
             "ll", "re", "ve", "t", "s", "m", "d", "o"}
SINGLE_LETTERS = {"a", "I"}
MAX_WORDS = 40000
PAIRS_PER_WORD = 12
MIN_PAIR_COUNT = 3
# Tatoeba writes most of its examples about Tom and Mary; as predictions
# they would be noise.
STOCK_NAMES = {"tom", "mary", "tom's", "mary's", "muiriel"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--frequencies", required=True)
    ap.add_argument("--sentences", required=True)
    ap.add_argument("--wordlist", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    allowed = set()
    allowed_lower = {}
    with open(args.wordlist, encoding="utf-8") as f:
        for line in f:
            w = line.strip()
            if not w:
                continue
            allowed.add(w)
            allowed_lower.setdefault(w.lower(), set()).add(w)

    fw = {}
    with open(args.frequencies, encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2 and parts[1].isdigit():
                fw[parts[0]] = int(parts[1])

    cased = collections.Counter()      # non-initial tokens, as written
    lower_total = collections.Counter()
    pairs = collections.Counter()
    opener = bz2.open if args.sentences.endswith(".bz2") else open
    with opener(args.sentences, "rt", encoding="utf-8") as f:
        for line in f:
            text = line.rstrip("\n").split("\t", 2)[-1]
            prev = "<s>"
            first = True
            for token in re.findall(r"[A-Za-z]+(?:'[A-Za-z]+)*|[.!?]", text):
                if SENTENCE_END.match(token):
                    prev = "<s>"
                    first = True
                    continue
                low = token.lower()
                lower_total[low] += 1
                if not first:
                    cased[token] += 1
                pairs[(prev, low)] += 1
                prev = low
                first = False

    def casing(low):
        """The usual spelling of a word: how it is written mid-sentence,
        else the word list's form."""
        forms = [(cased[w], w) for w in allowed_lower.get(low, ()) if cased[w]]
        if forms:
            return max(forms)[1]
        options = allowed_lower.get(low)
        if not options:
            return None
        return low if low in options else sorted(options)[0]

    fw_total = sum(fw.values())
    tt_total = sum(lower_total.values())
    scale = fw_total / tt_total

    counts = {}
    for low in set(fw) | {w for w, n in lower_total.items() if n >= 3}:
        if not WORD.fullmatch(low):
            continue
        word = casing(low)
        if word is None:
            continue
        if len(word) == 1 and word not in SINGLE_LETTERS:
            continue
        if low in FRAGMENTS or "'" in low or low not in fw:
            n = round(lower_total[low] * scale)
        else:
            n = fw[low]
        if n > 0:
            counts[word] = max(n, counts.get(word, 0))

    ranked = sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[:MAX_WORDS]
    vocab = {w.lower(): w for w, _ in ranked}
    with open(args.out + ".words", "w", encoding="utf-8") as f:
        for w, n in ranked:
            f.write(f"{w}\t{n}\n")

    following = collections.defaultdict(list)
    for (prev, low), n in pairs.items():
        if n < MIN_PAIR_COUNT or low not in vocab or (prev != "<s>" and prev not in vocab) \
                or low in STOCK_NAMES or prev in STOCK_NAMES:
            continue
        following[prev].append((n, vocab[low]))
    with open(args.out + ".pairs", "w", encoding="utf-8") as f:
        for prev in sorted(following):
            for n, w in sorted(following[prev], reverse=True)[:PAIRS_PER_WORD]:
                f.write(f"{prev}\t{w}\t{n}\n")
    print(f"{args.out}: {len(ranked)} words, "
          f"{sum(min(len(v), PAIRS_PER_WORD) for v in following.values())} pairs")


if __name__ == "__main__":
    main()
