#!/bin/bash
# Viewer input tool: type messages that the LLM (Aldric) will read next turn.
# Run this in a separate terminal while the game is running.

CHAT_FILE="$(dirname "$0")/../data/user_chat.txt"
cd "$(dirname "$0")/.." || exit 1

echo "=== Aldric Viewer Chat ==="
echo "Type messages to steer Aldric's decisions."
echo "Examples: 'avoid the water, go south', 'pick up items', 'explore west'"
echo "Press Ctrl+C to quit."
echo ""

while true; do
    read -r -p "You> " msg
    if [ -n "$msg" ]; then
        echo "$msg" > "$CHAT_FILE"
        echo "[Sent to Aldric: $msg]"
    fi
done
