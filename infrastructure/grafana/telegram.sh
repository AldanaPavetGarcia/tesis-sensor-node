#!/usr/bin/env bash
# Ayudante para los avisos de Grafana por Telegram.
#
#   ./telegram.sh chat-id   muestra los chats donde está el bot (para TELEGRAM_CHAT_ID)
#   ./telegram.sh test      manda un mensaje de prueba con el token y el chat del .env
#   ./telegram.sh enable    activa el contact point en Grafana
#   ./telegram.sh disable   lo desactiva
#
# Lee TELEGRAM_BOT_TOKEN y TELEGRAM_CHAT_ID de infrastructure/meteo-db/.env
# (el mismo .env que usa docker compose). Guía: docs/alertas-telegram.md

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ENV_FILE="$HERE/../meteo-db/.env"
EXAMPLE="$HERE/telegram/telegram.yml.example"
ACTIVE="$HERE/provisioning/alerting/telegram.yml"

load_env() {
  if [[ -f "$ENV_FILE" ]]; then
    set -a
    # shellcheck disable=SC1090
    . "$ENV_FILE"
    set +a
  fi
  if [[ -z "${TELEGRAM_BOT_TOKEN:-}" ]]; then
    echo "Falta TELEGRAM_BOT_TOKEN en $ENV_FILE (copiá .env.example a .env)." >&2
    exit 1
  fi
}

need_chat() {
  if [[ -z "${TELEGRAM_CHAT_ID:-}" ]]; then
    echo "Falta TELEGRAM_CHAT_ID en $ENV_FILE. Obtenelo con: ./telegram.sh chat-id" >&2
    exit 1
  fi
}

api() {
  curl -fsS "https://api.telegram.org/bot${TELEGRAM_BOT_TOKEN}/$1" "${@:2}"
}

case "${1:-}" in
  chat-id)
    load_env
    echo "Chats donde el bot recibió mensajes (mandá un mensaje en el grupo primero):"
    api getUpdates | python3 -c '
import json, sys
data = json.load(sys.stdin)
seen = {}
for update in data.get("result", []):
    msg = update.get("message") or update.get("channel_post") or update.get("my_chat_member") or {}
    chat = msg.get("chat")
    if chat:
        seen[chat["id"]] = chat.get("title") or chat.get("username") or chat.get("first_name", "")
if not seen:
    print("  (ninguno: agregá el bot al grupo, escribí algo y volvé a probar)")
for chat_id, name in seen.items():
    print(f"  TELEGRAM_CHAT_ID={chat_id}    # {name}")
'
    ;;
  test)
    load_env
    need_chat
    api sendMessage \
      --data-urlencode "chat_id=${TELEGRAM_CHAT_ID}" \
      --data-urlencode "parse_mode=HTML" \
      --data-urlencode "text=✅ <b>Prueba</b>: el bot de la estación lit-cordoba-01 puede escribir en este chat." \
      >/dev/null
    echo "Mensaje de prueba enviado. Si no llegó, revisá el token y el chat id."
    ;;
  enable)
    load_env
    need_chat
    cp "$EXAMPLE" "$ACTIVE"
    echo "Activado: $ACTIVE"
    echo "Reiniciá Grafana: (cd ../meteo-db && docker compose up -d grafana --force-recreate)"
    ;;
  disable)
    rm -f "$ACTIVE"
    echo "Desactivado. Reiniciá Grafana. La política de notificación queda como estaba;"
    echo "para volver a la de fábrica: Grafana > Alerting > Notification policies > Reset."
    ;;
  *)
    sed -n '2,10p' "$0"
    exit 1
    ;;
esac
