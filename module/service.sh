#!/system/bin/sh

MODDIR=${0%/*}
CFGDIR=/data/adb/dcfg
CONFIG="$CFGDIR/config.json"
CACHE="$MODDIR/config.cache"
TOOL="$MODDIR/bin/dcfg-cache"

mkdir -p "$CFGDIR"

LOGFILE=/dev/null
if [ -f "$MODDIR/debug-build" ]; then
  LOGFILE="$CFGDIR/dcfg.log"
  (umask 077; : > "$LOGFILE")
  chmod 0600 "$LOGFILE" 2>/dev/null
fi

chmod 0644 "$CONFIG" 2>/dev/null
chcon u:object_r:system_file:s0 "$CFGDIR" 2>/dev/null
chcon u:object_r:system_file:s0 "$CONFIG" 2>/dev/null

chmod 0755 "$TOOL" 2>/dev/null

if [ -x "$TOOL" ] && [ -f "$CONFIG" ]; then
  TMP="$CACHE.tmp"
  rm -f "$TMP"
  if "$TOOL" "$CONFIG" "$TMP" >> "$LOGFILE" 2>&1; then
    mv -f "$TMP" "$CACHE"
    chmod 0644 "$CACHE" 2>/dev/null
    echo "[service] rebuilt config cache" >> "$LOGFILE"
  else
    rm -f "$TMP"
    echo "[service] cache rebuild failed; previous cache retained" >> "$LOGFILE"
  fi
fi
