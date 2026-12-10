# The snapshot cases, shared by the Mac app's (snapshots.sh) and the Qt shell's (qt-snapshots.sh): sourced, not run.
# shellcheck shell=sh

# Links the packs of data dir $1 into the run's data dir $2: only them, read as they are. The store, logs, device, settings,
# readings and the rest are the run's own; the app refuses a snapshot run that links anything else (app::isolated).
# The index the dictionaries need is written: the runs' own, kept in build/snapshot-index, never the person's.
link_packs() {
  for f in dicts installed.json langid.ftz llm models opus packs.json tts; do
    if [ -e "$1/$f" ]; then ln -s "$1/$f" "$2/"; fi
  done
  mkdir -p build/snapshot-index && ln -s "$PWD/build/snapshot-index" "$2/index"
}
# The dictionary catalog's listings (Settings → Other dictionaries → its sheet): a fixture, no network.
export LEXIPEEK_CATALOG="$PWD/tests/data/catalog"
LONG="Am nächsten Morgen stand Anna früh auf, weil sie den ersten Zug in die Stadt nicht verpassen wollte. \
Draußen war es noch dunkel, und auf den Straßen lag eine dünne Schicht Schnee. Sie trank schnell einen Kaffee, \
zog ihren warmen Mantel an und ging zum Bahnhof. Der Zug war fast leer, nur ein alter Mann las seine Zeitung. \
Anna schaute aus dem Fenster und dachte an das Gespräch, das sie am Nachmittag führen musste. Ihr Chef hatte \
ihr gesagt, dass die Firma eine neue Abteilung eröffnen wolle und dass sie dafür die richtige Person sei. \
Sie war stolz, aber auch ein wenig nervös, denn sie hatte noch nie ein Team geleitet. In der Stadt angekommen, \
ging sie zuerst in eine kleine Bäckerei, kaufte ein Brötchen und setzte sich an einen Tisch am Fenster. \
Dort schrieb sie ihre Gedanken in ein Heft: was sie fragen wollte, was sie sich wünschte und was sie fürchtete. \
Als die Uhr zwölf schlug, wusste sie, dass sie bereit war. Das Gespräch dauerte länger als erwartet, aber am \
Ende gab ihr Chef ihr die Hand und sagte, er freue sich auf die Zusammenarbeit. Auf dem Heimweg schien die Sonne, \
der Schnee schmolz, und Anna lachte zum ersten Mal seit Wochen ohne Grund. Zu Hause rief sie ihre Schwester an \
und erzählte ihr alles, vom dunklen Morgen bis zum hellen Nachmittag."

# name | url (snap= names the shot; tab=dictionary opens that tab; full=1 the full entry; save=1 ☆ once it is final;
# open=<word> clicks that word in the card; section=<key> opens the first entry's section;
# window?page=…: the LexiPeek window, notes after the cards that fill them; look= looks up there; pin=1 the card pinned;
# \n in a text: a line break)
cases() {
  cat <<EOF
word-hausern|lookup?text=Häusern
word-article-noun|lookup?text=die Konjugation
word-one-dictionary|lookup?text=einundvierzig
word-haus-full|lookup?text=Haus&full=1
word-entry-one|lookup?text=Haus&entry=1
section-page-2|lookup?text=machen&full=1&section=rel&page=1
gloss-back|lookup?text=Ich mache die Tür zu&tab=dictionary&open=Tür&back=1
word-answer-en|lookup?text=Häusern&answer=en
word-machen-sections|lookup?text=machen&full=1
section-related|lookup?text=machen&full=1&section=rel
section-forms|lookup?text=machen&full=1&section=forms
gloss-open|lookup?text=Ich mache die Tür zu&tab=dictionary&open=Tür
gloss-open-full|lookup?text=Am nächsten Morgen stand Anna früh auf&tab=dictionary&open=aufstehen&full=1
word-ru|lookup?text=дом
phrase-translate|lookup?text=Ich mache die Tür zu
phrase-dictionary|lookup?text=Ich mache die Tür zu&tab=dictionary
phrase-quotes|lookup?text="привет" - сказала она
dashed-words|lookup?text=you—resentful&tab=dictionary
passage-translate|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.
passage-dictionary|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&tab=dictionary
long-translate|lookup?text=$LONG
long-dictionary|lookup?text=$LONG&tab=dictionary
long-whole|lookup?text=$LONG&whole=1
passage-english|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&method=fast
passage-whole|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&whole=1
passage-direct|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&method=direct
passage-llm|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&method=llm
phrase-llm|lookup?text=Ich mache die Tür zu&method=llm
passage-lines|lookup?text=Erste Zeile.\nZweite Zeile, etwas länger als die erste.\n\nEin neuer Absatz nach einer Leerzeile.
passage-bullets|lookup?text=Einkaufsliste:\n• Brot\n• Milch und Butter\n• drei Äpfel aus dem Garten
passage-numbered|lookup?text=1. Den Ofen auf 180 Grad vorheizen.\n2. Die Butter schmelzen.\n3. Alles gut verrühren und backen.
passage-ru|lookup?text=Вчера мы долго гуляли по парку. Погода была тёплой, и мы не хотели возвращаться домой.
french|lookup?text=Le chat dort sur le canapé depuis ce matin.
unknown-symbols|lookup?text=+++ 42 ### 17 *** 9
unknown-words|lookup?text=Blorvik tanquo meseral fintu dravok.
input|input
selection-failed|unread
no-access|noaccess
word-pinned|lookup?text=Haus&pin=1
word-saved|lookup?text=Häusern&save=1
word-baume-saved|lookup?text=Bäume&tab=dictionary&save=1
article-saved|lookup?text=das Haus
phrase-saved|lookup?text=Ich mache die Tür zu&save=1
passage-saved|lookup?text=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.&save=1
notes-words|window?page=words
notes-phrases|window?page=phrases
notes-history|window?page=history
window-help|window?page=help
window-empty|window?page=lookup
window-lookup|window?page=lookup&look=Häusern
window-passage|window?page=lookup&look=Der Hund schläft im Garten. Die Kinder spielen draußen, bis es dunkel wird.
EOF
}

# The icon at a selection with its line beside it (spec M12; Mac only): peek = Beside the icon's choice (0 nothing, 1 a
# word's translation, 2 words and phrases), grammar=1 Grammar in the line, pending=1 its "…" while the translation runs.
icon_cases() {
  cat <<EOF
icon-word|icon?text=Häusern&peek=1
icon-word-none|icon?text=Häusern&peek=0
icon-word-grammar|icon?text=Haus&peek=1&grammar=1
icon-form-grammar|icon?text=Häusern&peek=2&grammar=1
icon-verb-grammar|icon?text=fand&peek=1&grammar=1
icon-long-grammar|icon?text=zumachen&peek=1&grammar=1
icon-phrase-grammar|icon?text=Ich mache die Tür zu&peek=2&grammar=1
icon-phrase|icon?text=Ich mache die Tür zu&peek=2
icon-phrase-words|icon?text=Ich mache die Tür zu&peek=1
icon-pending|icon?text=Ich mache die Tür zu&peek=2&pending=1
icon-sentence|icon?text=Der Hund schläft im Garten, während die Kinder draußen bis spät in den Abend hinein spielen.&peek=2
EOF
}

# The first-run window on an empty data dir: name | step | a file of the data dir copied in before it.
firstrun_cases() {
  cat <<EOF
firstrun-access|access|
firstrun-list|list|
firstrun-list-error|list-error|
firstrun-pair|pair|packs.json
firstrun-download|download|
firstrun-error|error|
firstrun-done|done|installed.json
firstrun-done-later|done-later|
EOF
}

# AI on (Claude; no key, no network: LEXIPEEK_AI_REPLIES answers from files), a third instance with its own data dir and
# languages you learn (Russian → German, English; study-*: a text in Russian) and Read aloud on (read-*, study-*: ▶):
# name | url | the answers (word, phrase) or
# "error" (the provider says 401). method=ai: AI translation picked in the card; tab=analysis|context: that AI tab clicked.
ai_cases() {
  cat <<EOF
ai-word-translate|lookup?text=Häusern&method=ai&tab=translate|word
ai-word-analysis|lookup?text=Häusern&tab=analysis|word
ai-word-context|lookup?text=Häusern&tab=context|word
ai-phrase-translate|lookup?text=Ich mache die Tür zu&method=ai|phrase
ai-phrase-analysis|lookup?text=Ich mache die Tür zu&tab=analysis|phrase
ai-phrase-context|lookup?text=Ich mache die Tür zu&tab=context|phrase
ai-error|lookup?text=Bäume&tab=analysis|error
read-word|lookup?text=Häusern&tab=dictionary|word
read-phrase|lookup?text=Ich mache die Tür zu&tab=translate|phrase
read-loading|lookup?text=gescheitert&tab=dictionary&read=loading|word
read-making|lookup?text=Häusern&tab=dictionary&read=making|word
read-playing|lookup?text=Häusern&tab=dictionary&read=ready|word
study-word|lookup?text=дом&tab=dictionary|word
study-word-translate|lookup?text=дом&tab=translate|word
study-phrase|lookup?text=Мы идём домой&tab=translate|phrase
study-phrase-dictionary|lookup?text=Мы идём домой&tab=dictionary|phrase
study-word-analysis|lookup?text=дом&tab=analysis|word
EOF
}

# The fake provider's answers (as a model would give them), per kind of text.
ai_fixtures() {
  mkdir -p "$1/word" "$1/phrase"
  cat >"$1/word/quick.json" <<'EOF'
{"base":"Haus","article":"das","plural":"die Häuser","pos":"сущ., ср. р.","forms":"","irregular":false,"form_of":"дательный падеж, мн. ч.","meanings":["дом","здание","семья, род"],"translation":""}
EOF
  cat >"$1/word/analysis.json" <<'EOF'
{"grammar":"**Häusern** — дательный падеж множественного числа от **das Haus**.\nВо множественном числе: **die Häuser**, в дательном добавляется **-n**: *in den Häusern*.","words":["**das Haus** — дом","**das Gebäude** — здание","**das Heim** — домашний очаг"]}
EOF
  cat >"$1/word/context.json" <<'EOF'
{"explanation":"Форма встречается после предлогов с дательным падежом: *in*, *aus*, *von*. Нейтральное слово, любой стиль.","examples":[{"text":"In den alten **Häusern** wohnen viele Familien.","translation":"В старых домах живёт много семей."},{"text":"Aus den **Häusern** kam Musik.","translation":"Из домов доносилась музыка."},{"text":"Zwischen den **Häusern** ist ein kleiner Park.","translation":"Между домами есть маленький парк."}]}
EOF
  cat >"$1/phrase/quick.json" <<'EOF'
{"base":"","article":"","plural":"","pos":"","forms":"","irregular":false,"form_of":"","meanings":[],"translation":"Я закрываю дверь."}
EOF
  cat >"$1/phrase/analysis.json" <<'EOF'
{"grammar":"**mache … zu** — отделяемый глагол **zumachen**: приставка **zu** уходит в конец предложения.\n**die Tür** — винительный падеж (прямое дополнение), артикль *die* не меняется.","words":["**zumachen** — закрывать","**die Tür** — дверь"]}
EOF
  cat >"$1/phrase/context.json" <<'EOF'
{"explanation":"Обычная разговорная фраза; **zumachen** проще и разговорнее, чем *schließen*.","examples":[{"text":"Kannst du bitte das Fenster **zumachen**?","translation":"Можешь, пожалуйста, закрыть окно?"},{"text":"Ich **mache** den Laden um sechs **zu**.","translation":"Я закрываю магазин в шесть."},{"text":"**Mach** die Augen **zu**!","translation":"Закрой глаза!"}]}
EOF
}

# The settings window's shots, written by the app at launch: every section × tab (settings-<section>[-<tab>]); AI's
# and Card → Opening also with AI on (-on, from the AI instance), Translation with languages you learn ticked.
settings_shots() {
  echo settings-languages-packs settings-languages-translation settings-languages-translation-empty \
    settings-languages-translation-on \
    settings-languages-other-dictionaries settings-card-opening settings-card-opening-on settings-card-article \
    settings-card-appearance settings-ai-connection settings-ai-connection-on settings-ai-modules settings-ai-modules-on \
    settings-general-system settings-general-keys settings-read settings-read-on settings-sync-sync settings-sync-anki \
    settings-sync-anki-on settings-sync-anki-off about catalog
}


# A sync folder with other devices' logs (InkPeek's format): an InkPeek reader, LexiPeek on Windows and an earlier Mac.
sync_fixture() {
  for d in "boox-7hq2mzta|inkpeek|Boox Note Air4 C" "win-r4dn6wpe|lexipeek|Desktop" "mac-k3fw2xqa|lexipeek|MacBook Air"; do
    id=${d%%|*} rest=${d#*|}
    mkdir -p "$1/inkpeek-log/$id"
    printf '{"device":"%s","app":"%s","name":"%s","created":1790553600000}\n' "$id" "${rest%%|*}" "${rest#*|}" >"$1/inkpeek-log/$id/device.json"
  done
  cat >"$1/inkpeek-log/boox-7hq2mzta/2026-10.jsonl" <<'LOG'
{"t":[1793145600000,0],"d":"boox-7hq2mzta","op":"saved.put","text":"Brief","kind":"word","lang":"ru","meaning":"der Brief — письмо"}
{"t":[1793145601000,0],"d":"boox-7hq2mzta","op":"history.seen","text":"Brief","kind":"word","lang":"ru","meaning":"der Brief — письмо","c":1}
LOG
  cat >"$1/inkpeek-log/win-r4dn6wpe/2026-10.jsonl" <<'LOG'
{"t":[1793318400000,0],"d":"win-r4dn6wpe","op":"saved.put","text":"Schule","kind":"word","lang":"ru","meaning":"die Schule — школа"}
{"t":[1793318460000,0],"d":"win-r4dn6wpe","op":"saved.put","text":"Guten Morgen!","kind":"phrase","lang":"ru","meaning":"Доброе утро!"}
{"t":[1793318470000,0],"d":"win-r4dn6wpe","op":"history.seen","text":"Brief","kind":"word","lang":"ru","meaning":"der Brief — письмо","c":2}
LOG
  cat >"$1/inkpeek-log/mac-k3fw2xqa/2026-10.jsonl" <<'LOG'
{"t":[1792972800000,0],"d":"mac-k3fw2xqa","op":"history.seen","text":"Zug","kind":"word","lang":"ru","meaning":"der Zug — поезд","c":1}
LOG
}
