# Avisos por Telegram

Grafana manda las alertas de la estación (pila baja, pila crítica, nodo sin
datos, panel sin tensión) a un grupo de Telegram. No hace falta programar nada:
Telegram es un destino que Grafana trae de fábrica. Este repo deja el
contact point, la política y la plantilla del mensaje listos para activar.

Ejemplo de mensaje:

```text
🔴 Pila crítica — cargar manualmente
La pila del nodo lit-cordoba-01 está por debajo de 3,40 V.
El ESP32 entró en reposo para proteger la pila...

✅ Resuelto: Nodo sin datos con la pila baja
```

## Archivos

| Archivo | Qué es |
|---|---|
| `infrastructure/grafana/telegram/telegram.yml.example` | Contact point, política de notificación y plantilla del mensaje. |
| `infrastructure/grafana/telegram.sh` | Ayudante: obtener el chat id, mandar una prueba, activar y desactivar. |
| `infrastructure/meteo-db/.env.example` | Variables `TELEGRAM_BOT_TOKEN` y `TELEGRAM_CHAT_ID`. |

El contact point viene **desactivado** (extensión `.example`): Grafana valida
el token al arrancar y, si estuviera activo sin token, no iniciaría. Así el
stack sigue levantando igual para quien no use Telegram.

## Puesta en marcha (una sola vez)

1. **Crear el bot.** En Telegram, abrir un chat con **@BotFather**, enviar
   `/newbot` y seguir los pasos. Al final da un token del estilo
   `123456789:AA...`. Ese token es secreto: no va al repo.
2. **Crear el grupo.** Por ejemplo "Estación LIT", con las personas que deben
   recibir los avisos. Agregar el bot al grupo y escribir cualquier mensaje.
3. **Completar el `.env`:**

   ```bash
   cd infrastructure/meteo-db
   cp .env.example .env      # si todavía no existe
   nano .env                 # pegar TELEGRAM_BOT_TOKEN
   ```

4. **Obtener el chat id del grupo** y copiarlo al `.env` como
   `TELEGRAM_CHAT_ID` (es un número negativo):

   ```bash
   cd ../grafana
   ./telegram.sh chat-id
   ```

5. **Probar** que el bot puede escribir en el grupo:

   ```bash
   ./telegram.sh test
   ```

6. **Activar y reiniciar Grafana:**

   ```bash
   ./telegram.sh enable
   cd ../meteo-db && docker compose up -d grafana --force-recreate
   ```

7. **Verificar en Grafana:** Alerting → Contact points → `telegram-tesis` →
   *Test*. Tiene que llegar un mensaje al grupo.

## Cómo se comporta

- Todas las alertas de Grafana van al grupo (política por defecto).
- Alertas que saltan juntas se agrupan en un solo mensaje (espera 30 s).
- Si el problema sigue, lo recuerda cada 6 horas.
- Cuando se resuelve, manda un mensaje "Resuelto".
- Las alertas `critical` llevan 🔴 y las `warning` 🟠.

Para cambiar esos tiempos, editar `policies` en el `.example` y volver a
ejecutar `./telegram.sh enable`.

## Requisitos y límites

- La Raspberry necesita salida a internet hacia `api.telegram.org` (HTTPS).
  No hace falta abrir puertos ni IP pública.
- **Si se cae la Raspberry o Grafana no llega ningún aviso**, tampoco el de
  "se cayó". Para cubrir eso conviene un monitor externo que espere un latido
  periódico (por ejemplo Healthchecks.io o Uptime Kuma) y avise si deja de
  llegar.
- `./telegram.sh disable` quita el contact point, pero la política de
  notificación queda guardada en Grafana. Para volver a la de fábrica:
  Alerting → Notification policies → *Reset*.
