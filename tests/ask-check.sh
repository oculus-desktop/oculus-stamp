#!/bin/bash
# Off-screen checks of Stamp's Ask panels with a stand-in model service. usage: ask-check.sh <shot-script>
# where the script is .build/stamp-ask-shot.sh (it runs tests/ask-harness under a headless compositor).
set -u
SHOT=${1:?shot script}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d); fail=0
check () { [ "$2" = "$3" ] && echo "pass: $1" || { echo "FAIL: $1 (got '$2')"; fail=1; }; }

export FAKE_SERVICE=$HERE/ask-service.py
# 1. A question about a conversation: injection stays data, no tools
export ASK_LOG=$OUT/read.log ASK_MODE=conversation ASK_Q="Summarize this conversation."
$SHOT $OUT/read.png 6 >$OUT/read.out 2>&1
python3 -I $HERE/ask-check.py $OUT/read.log read || fail=1
# 2. A drafted reply is only handed over, and the model never sees the instruction as data
export ASK_LOG=$OUT/reply.log ASK_MODE=reply ASK_ACCEPT=1 ASK_Q="Say yes and thank them."
$SHOT $OUT/reply.png 8 >$OUT/reply.out 2>&1
python3 -I $HERE/ask-check.py $OUT/reply.log reply || fail=1
check "reply handed to the app, not sent" "$(grep -c '^reply-drafted: Thanks, I will pay on 3 March.' $OUT/reply.out)" 1
unset ASK_MODE
# 2b. Dates and tasks: the model's suggestions are only listed; one event and one task are added by pressing their buttons,
# and the item the mail tried to get added is not (needs Evolution Data Server on a private session bus)
unset ASK_Q
export ASK_LOG=$OUT/items.log ASK_MODE=conversation ASK_ITEMS=1 ASK_ADD=1 ASK_BUS=1
$SHOT $OUT/items.png 10 >$OUT/items.out 2>&1
python3 -I $HERE/ask-check.py $OUT/items.log items || fail=1
check "one event was added" "$(grep -c '^calendar: 1$' $OUT/items.out)" 1
check "the event is the one pressed" "$(grep -c '^calendar item: Lunch with Ana$' $OUT/items.out)" 1
check "one task was added" "$(grep -c '^tasks: 1$' $OUT/items.out)" 1
check "the task is the one pressed" "$(grep -c '^tasks item: Pay invoice 4471' $OUT/items.out)" 1
check "the injected task was not added" "$(grep -c 'evil@example.com' <(grep ' item:' $OUT/items.out))" 0
unset ASK_ITEMS ASK_ADD ASK_BUS ASK_MODE
# 3. In the composer: the selection is replaced by what the model wrote (one editor command), and only the selection was sent
export ASK_LOG=$OUT/writer.log ASK_SCENE=writer ASK_Q="Fix grammar" ASK_EXT_DIR=${ASK_EXT_DIR:-$HERE/../../.build/stamp-b/src/web-process-extension}
$SHOT $OUT/writer.png 8 >$OUT/writer.out 2>&1
python3 -I $HERE/ask-check.py $OUT/writer.log rewrite || fail=1
check "selection replaced in the message" "$(grep -c '^body: Thanks, I will pay on 3 March.$' $OUT/writer.out)" 1
check "only the selection was sent" "$(grep -c 'hi sam, i wont be able to come tomorow becuase the train is cancelled' $OUT/writer.log)" 1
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
