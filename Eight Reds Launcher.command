#!/bin/bash
# Abre a janela que compila o Eight Reds. Faz primeiro o launcher neste Mac, em poucos segundos.
cd "$(dirname "$0")" || exit 1
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install
    echo "Faltam as ferramentas de programação da Apple. Instala-as na janela que abriu e abre isto outra vez."
    exit 1
fi
echo "A preparar o launcher..."
if bash lancador/fazer_lancador.sh --abrir; then
    echo "O launcher está aberto. Podes fechar esta janela."
else
    echo "[ERRO] Não foi possível preparar o launcher."
    exit 1
fi
