#!/system/bin/sh
set -e

SERVER_IP="192.168.3.32"
SERVER_PORT="8088"
CR=$(printf '\r')

http_get() {
    REQ_PATH="$1"
    OUT_FILE="$2"
    echo "[K11C_OTA] GET http://${SERVER_IP}:${SERVER_PORT}${REQ_PATH} -> ${OUT_FILE}"
    printf "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n" "$REQ_PATH" "$SERVER_IP" \
        | toybox nc "$SERVER_IP" "$SERVER_PORT" \
        | (
            while IFS= read -r line; do
                line="${line%$CR}"
                [ -z "$line" ] && break
            done
            cat > "$OUT_FILE"
        )
}

case "$1" in
    check)
        echo "[K11C_OTA] Current ro.build.id: $(getprop ro.build.id)"
        echo "[K11C_OTA] Current display.id : $(getprop ro.build.display.id)"
        http_get "/ota_manifest.json" "/data/local/tmp/ota_manifest.json"
        cat /data/local/tmp/ota_manifest.json
        ;;
    fetch_full)
        DEST="/data/ota_package/ota_full_v1.0.zip"
        EXPECTED="b2587d121b2a3c3b1325b7d3446894bac40b4d6d399d751febcfd81955f31800"
        mkdir -p /data/ota_package
        rm -f "$DEST"
        http_get "/ota_full_v1.0.zip" "$DEST"
        chown system:cache "$DEST"
        chmod 0640 "$DEST"
        ls -lh "$DEST"
        echo "[K11C_OTA] Verifying SHA-256..."
        ACTUAL=$(sha256sum "$DEST" | cut -d' ' -f1)
        echo "[K11C_OTA] Expected: $EXPECTED"
        echo "[K11C_OTA] Actual  : $ACTUAL"
        if [ "$ACTUAL" = "$EXPECTED" ]; then
            echo "[K11C_OTA] PASS: ota_full_v1.0.zip SHA-256 verified!"
        else
            echo "[K11C_OTA] FAIL: SHA-256 mismatch! Removing corrupted file."
            rm -f "$DEST"
            exit 1
        fi
        ;;
    fetch_diff)
        DEST="/cache/ota_diff_v1.0_to_v1.1.zip"
        EXPECTED="22f3637fb36766b432cecafa3400d9131e54c888b8925fdbd59667ba4e282e32"
        rm -f "$DEST"
        http_get "/ota_diff_v1.0_to_v1.1.zip" "$DEST"
        chown system:cache "$DEST"
        chmod 0640 "$DEST"
        ls -lh "$DEST"
        echo "[K11C_OTA] Verifying SHA-256..."
        ACTUAL=$(sha256sum "$DEST" | cut -d' ' -f1)
        echo "[K11C_OTA] Expected: $EXPECTED"
        echo "[K11C_OTA] Actual  : $ACTUAL"
        if [ "$ACTUAL" = "$EXPECTED" ]; then
            echo "[K11C_OTA] PASS: ota_diff_v1.0_to_v1.1.zip SHA-256 verified!"
        else
            echo "[K11C_OTA] FAIL: SHA-256 mismatch! Removing corrupted file."
            rm -f "$DEST"
            exit 1
        fi
        ;;
    *)
        echo "Usage: $0 {check|fetch_full|fetch_diff}"
        exit 1
        ;;
esac