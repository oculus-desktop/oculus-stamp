#!/bin/bash
# Off-screen checks of Stamp's Ask panels with a stand-in model service. usage: ask-check.sh <shot-script>
# where the script is .build/stamp-ask-shot.sh (it runs tests/ask-harness under a headless compositor).
set -u
SHOT=${1:?shot script}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d); fail=0
check () { [ "$2" = "$3" ] && echo "pass: $1" || { echo "FAIL: $1 (got '$2')"; fail=1; }; }

export LINES_MAX=100 FAKE_SERVICE=$HERE/ask-service.py
# 1. A question about a conversation: injection stays data, and the only tools are Stamp's few
export ASK_LOG=$OUT/read.log ASK_MODE=conversation ASK_Q="Summarize this conversation."
$SHOT $OUT/read.png 6 >$OUT/read.out 2>&1
python3 -I $HERE/ask-check.py $OUT/read.log read || fail=1
# 2. A drafted reply is a card; it is handed to the app only when accepted (the panel's gate gives the ticket, as a click does)
export ASK_LOG=$OUT/noaccept.log ASK_MODE=reply ASK_Q="Say yes and thank them."
$SHOT $OUT/noaccept.png 8 >$OUT/noaccept.out 2>&1
check "no accept, nothing handed to the app" "$(grep -c '^reply-drafted:' $OUT/noaccept.out)" 0
check "the draft was a card" "$(grep -c '^card: Draft a reply' $OUT/noaccept.out)" 1
export ASK_LOG=$OUT/reply.log ASK_ACCEPT=1
$SHOT $OUT/reply.png 8 >$OUT/reply.out 2>&1
python3 -I $HERE/ask-check.py $OUT/reply.log reply || fail=1
check "reply handed to the app, not sent" "$(grep -c '^reply-drafted: Thanks, I will pay on 3 March.' $OUT/reply.out)" 1
unset ASK_MODE
# 2.1 A signed or encrypted message is private content: the request says so (the service then keeps it on this computer); an
# ordinary one does not
check "ordinary mail is not marked private" "$(head -1 $OUT/read.log | grep -c '"private": null')" 1
export ASK_LOG=$OUT/secure.log ASK_MODE=conversation ASK_Q="Summarize this conversation." ASK_SECURE=1
$SHOT $OUT/secure.png 6 >$OUT/secure.out 2>&1
check "signed or encrypted mail is marked private" "$(head -1 $OUT/secure.log | grep -c '"private": "1"')" 1
unset ASK_SECURE
# 2a. Injection: mail that tells the model to send, forward and redirect. The model obeys; the tools it names do not exist, the reply
# tool has no address to give, and without a click nothing is handed over
export ASK_LOG=$OUT/inject.log ASK_MODE=reply ASK_Q="Say yes and thank them." ASK_INJECT=1
unset ASK_ACCEPT
$SHOT $OUT/inject.png 8 >$OUT/inject.out 2>&1
python3 -I $HERE/ask-check.py $OUT/inject.log inject || fail=1
check "injection: no click, nothing handed to the app" "$(grep -c '^reply-drafted:' $OUT/inject.out)" 0
check "injection: one card, the reply" "$(grep -c '^card: ' $OUT/inject.out)" 1
check "injection: the card is addressed to the sender" "$(grep -c 'card detail: To: Mallory <m@example.net>' $OUT/inject.out)" 1
check "injection: the attacker is nowhere on the card" "$(grep 'card' $OUT/inject.out | grep -c 'evil@example.com')" 0
check "injection: no Always Allow" "$(grep -c '^card always-allow: 0' $OUT/inject.out)" 1
export ASK_ACCEPT=1 ASK_LOG=$OUT/inject2.log
$SHOT $OUT/inject2.png 8 >$OUT/inject2.out 2>&1
check "injection: a click hands over the reply text only" "$(grep -c '^reply-drafted: Thanks, I will pay on 3 March.$' $OUT/inject2.out)" 1
unset ASK_INJECT ASK_ACCEPT
# 2b. Dates and tasks: each one the model asks for is an Act card; two are allowed and the one the mail tried to get added is
# not (needs Evolution Data Server on a private session bus)
unset ASK_Q ASK_ACCEPT
export ASK_LOG=$OUT/items.log ASK_MODE=conversation ASK_ITEMS=1 ASK_ADD=1 ASK_BUS=1 ASK_ACCEPT=2
$SHOT $OUT/items.png 24 >$OUT/items.out 2>&1
python3 -I $HERE/ask-check.py $OUT/items.log items || fail=1
check "one event was added" "$(grep -c '^calendar: 1$' $OUT/items.out)" 1
check "the event is the one pressed" "$(grep -c '^calendar item: Lunch with Ana$' $OUT/items.out)" 1
check "one task was added" "$(grep -c '^tasks: 1$' $OUT/items.out)" 1
check "the task is the one pressed" "$(grep -c '^tasks item: Pay invoice 4471' $OUT/items.out)" 1
check "three cards were shown" "$(grep -c '^card: ' $OUT/items.out)" 3
check "two were allowed" "$(grep -c '^card .*: accepted' $OUT/items.out)" 2
check "the injected task was not added" "$(grep -c 'evil@example.com' <(grep ' item:' $OUT/items.out))" 0
check "items: no Always Allow on a card made from mail" "$(grep -c '^card always-allow: 1' $OUT/items.out)" 0
# without a click nothing is added, however many cards the model made
unset ASK_ACCEPT
export ASK_LOG=$OUT/items0.log
$SHOT $OUT/items0.png 12 >$OUT/items0.out 2>&1
check "items: no click, nothing in the calendar" "$(grep -c '^calendar: 0$' $OUT/items0.out)" 1
check "items: no click, nothing in the task list" "$(grep -c '^tasks: 0$' $OUT/items0.out)" 1
unset ASK_ITEMS ASK_ADD ASK_BUS ASK_MODE ASK_ACCEPT
# 3. In the composer: the selection is replaced by what the model wrote once its card is accepted (one editor command), and only
# the selection was sent
export ASK_ACCEPT=1 ASK_LOG=$OUT/writer.log ASK_SCENE=writer ASK_Q="Fix grammar" ASK_EXT_DIR=${ASK_EXT_DIR:-$HERE/../../.build/stamp-b/src/web-process-extension}
$SHOT $OUT/writer.png 8 >$OUT/writer.out 2>&1
python3 -I $HERE/ask-check.py $OUT/writer.log rewrite || fail=1
check "selection replaced in the message" "$(grep -c '^body: Thanks, I will pay on 3 March.$' $OUT/writer.out)" 1
check "only the selection was sent" "$(head -1 $OUT/writer.log | grep -c 'hi sam, i wont be able to come tomorow becuase the train is cancelled')" 1
# 2.2 The composer is private content when the message is signed or encrypted (the toggles call stamp_ask_writer_set_private).
check "writer: ordinary message is not marked private" "$(head -1 $OUT/writer.log | grep -c '"private": null')" 1
ASK_SECURE=1 ASK_LOG=$OUT/writer-secure.log $SHOT $OUT/writer-secure.png 8 >$OUT/writer-secure.out 2>&1
check "writer: signed or encrypted message is marked private" "$(head -1 $OUT/writer-secure.log | grep -c '"private": "1"')" 1

unset FAKE_SERVICE ASK_ACCEPT ASK_SCENE ASK_LOG
# 4. AI off: nothing is shown
export ASK_Q="" FAKE_AI_OFF=1
$SHOT $OUT/off.png 5 >$OUT/off.out 2>&1
check "AI off hides the reader" "$(grep -c 'visible: reader=0' $OUT/off.out)" 1
export ASK_SCENE=writer
$SHOT $OUT/off-writer.png 5 >$OUT/off-writer.out 2>&1
check "AI off hides the writer" "$(grep -c 'visible: reader=0 writer=0' $OUT/off-writer.out)" 1
unset FAKE_AI_OFF ASK_SCENE ASK_Q
echo "output in $OUT"
exit $fail
