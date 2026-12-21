#!/usr/bin/env bash
# Genera el certificado autofirmado del servidor HTTPS local de AxTarget Care.
#
# Uso:  tools/certs/gen_cert.sh <directorio_de_salida>
#
# Lo invoca automáticamente components/axt_net/CMakeLists.txt cuando faltan
# los archivos. Los .pem NO se versionan (.gitignore): cada unidad debe tener
# su propio certificado, porque la app fija la huella SHA-256 que el dispositivo
# publica por BLE.
#
# El certificado es autofirmado y solo protege el canal local entre el teléfono
# y la pulsera; la autenticación del API la hace el token Bearer que genera el
# firmware.
set -eu

# Git Bash (MSYS2) convierte los argumentos que empiezan por "/" en rutas de
# Windows, lo que rompe "-subj /C=MX/...". Se desactiva esa conversión.
export MSYS2_ARG_CONV_EXCL='*'
export MSYS_NO_PATHCONV=1

OUT="${1:-$(cd "$(dirname "$0")" && pwd)/../../components/axt_net/certs}"
mkdir -p "$OUT"

# Se trabaja con nombres relativos dentro del directorio de salida: openssl es
# un binario nativo y no entiende rutas POSIX como /tmp/... en Git Bash.
cd "$OUT"

DAYS="${AXT_CERT_DAYS:-3650}"

if ! command -v openssl >/dev/null 2>&1; then
    echo "gen_cert.sh: se necesita openssl en el PATH" >&2
    exit 1
fi

# RSA 2048: el conjunto mbedTLS por defecto del ESP32-S3 lo soporta sin
# configuraciones adicionales de curva.
openssl req -x509 -newkey rsa:2048 -sha256 -nodes \
    -keyout prkey.pem -out servercert.pem -days "$DAYS" \
    -subj "/C=MX/O=AxTarget Care/CN=axtarget-care.local" \
    -addext "subjectAltName=DNS:axtarget-care.local,DNS:axtarget-care,IP:192.168.4.1" \
    -addext "basicConstraints=critical,CA:FALSE" \
    -addext "keyUsage=critical,digitalSignature,keyEncipherment" \
    -addext "extendedKeyUsage=serverAuth" >/dev/null

if [ ! -s servercert.pem ] || [ ! -s prkey.pem ]; then
    echo "gen_cert.sh: openssl no generó el certificado" >&2
    exit 1
fi

chmod 600 prkey.pem 2>/dev/null || true

# Huella SHA-256 del DER, en el mismo formato que publica axt_net.c por BLE.
openssl x509 -in servercert.pem -noout -fingerprint -sha256 \
    | sed 's/^.*=//; s/://g' | tr 'A-F' 'a-f' > fingerprint.txt

echo "gen_cert.sh: certificado generado en $OUT (validez $DAYS días)"
echo "gen_cert.sh: huella SHA-256 $(cat fingerprint.txt)"
