# Script de despliegue al servidor Oracle Cloud.
# Sube los ficheros de cloud/ por scp y lanza install.sh en remoto.
#
# Ejecutar desde la raiz del repositorio:
#   powershell -ExecutionPolicy Bypass -File ./cloud/server-bootstrap/deploy.ps1 `
#       -Server usuario@host -Key ruta\a\la\clave_privada

param(
    [Parameter(Mandatory)][string]$Server,   # usuario@host del servidor
    [Parameter(Mandatory)][string]$Key       # ruta de la clave privada SSH
)

$ErrorActionPreference = "Stop"

# Carpeta de trabajo en el servidor.
$Remote = "/home/opc/pl2-cloud"

# Calculo la ruta de cloud/ a partir de la ubicacion del propio script.
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$CloudDir  = Resolve-Path "$ScriptDir\.."

Write-Host "Servidor: $Server"
Write-Host "Local:    $CloudDir"
Write-Host "Remoto:   $Remote"
Write-Host

# 1) Aseguro que existe la carpeta destino en el servidor.
Write-Host "Paso 1: creando carpeta remota..."
ssh -i $Key $Server "mkdir -p $Remote/server-bootstrap"

# 2) Subo cada subcarpeta de cloud/ al servidor.
#    El "/." al final del origen le dice a scp que copie el contenido
#    de la carpeta, no la carpeta dentro de la destino.
Write-Host "Paso 2: subiendo ficheros..."
scp -i $Key -r "$CloudDir\server-bootstrap\." "${Server}:${Remote}/server-bootstrap/"
scp -i $Key -r "$CloudDir\api\."              "${Server}:${Remote}/api/"
scp -i $Key -r "$CloudDir\web\."              "${Server}:${Remote}/web/"
scp -i $Key -r "$CloudDir\proxy\."            "${Server}:${Remote}/proxy/"
scp -i $Key -r "$CloudDir\db\."               "${Server}:${Remote}/db/"

# 3) Lanzo install.sh en el servidor para que monte todo lo que falte.
Write-Host "Paso 3: ejecutando install.sh en el servidor..."
ssh -i $Key $Server "bash $Remote/server-bootstrap/install.sh"

Write-Host
Write-Host "Despliegue completado."
