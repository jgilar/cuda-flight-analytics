#!/bin/bash
# Script de instalacion del stack PL2 en el servidor.
# Crea las carpetas, descarga las imagenes Docker y registra el servicio
# systemd que arranca el stack automaticamente al encender la maquina.

set -e

WORKSPACE=/home/opc/pl2-cloud
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

echo "Instalacion del stack PL2 en $WORKSPACE"
echo

# 1) Crear las carpetas necesarias (no falla si ya existen).
echo "Paso 1: creando carpetas..."
mkdir -p $WORKSPACE/api
mkdir -p $WORKSPACE/web
mkdir -p $WORKSPACE/proxy
mkdir -p $WORKSPACE/db
mkdir -p $WORKSPACE/data/postgres
mkdir -p $WORKSPACE/server-bootstrap

chown -R opc:opc $WORKSPACE
chmod -R 755 $WORKSPACE
chmod 755 $WORKSPACE/server-bootstrap/install.sh

# 2) Descargar las imagenes Docker que vamos a usar.
echo "Paso 2: descargando imagenes Docker..."
docker pull postgres:16-alpine
docker pull python:3.12-slim-bookworm
docker pull nginx:alpine

# 3) Copiar el unit de systemd a /etc/systemd/system y registrarlo.
#    Asi el stack arrancara solo cuando se encienda la maquina.
echo "Paso 3: instalando el servicio systemd..."
sudo cp $SCRIPT_DIR/pl2-cloud.service /etc/systemd/system/pl2-cloud.service
sudo chmod 644 /etc/systemd/system/pl2-cloud.service
sudo systemctl daemon-reload
sudo systemctl enable pl2-cloud.service

echo
echo "Instalacion completada."
echo "Para arrancar el stack manualmente:"
echo "  cd $WORKSPACE && docker compose up -d"
