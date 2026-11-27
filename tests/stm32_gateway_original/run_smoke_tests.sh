#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
for id in 0 1 2 3 4 5; do
 gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -DAPP_NODE_ID=$id -DAPP_VREF_CAL_VALUE=1500 \
   -Itests/mock -Istm32/Core_Inc -fsyntax-only stm32/Core_Src/app.c stm32/Core_Src/gateway_uart.c
done
for t in test_mesh test_cmd_reordering test_recovery test_loss_stress; do
 gcc -std=c11 -O1 -Istm32/Core_Inc stm32/Core_Src/mesh_core.c "tests/$t.c" -o "/tmp/$t"
 "/tmp/$t"
done
gcc -std=c11 -Wall -Wextra -Werror -DAPP_NODE_ID=0 -Itests/mock -Istm32/Core_Inc \
 stm32/Core_Src/gateway_uart.c tests/test_gateway_uart.c -o /tmp/test_gateway_uart
/tmp/test_gateway_uart
node --check tests/dashboard.js
g++ -std=gnu++17 -fsyntax-only -Wall -Wextra -Itests/esp_mock \
 -Iesp32_s3/SmartStreetGateway -x c++ esp32_s3/SmartStreetGateway/SmartStreetGateway.ino
printf 'PASS: syntax-only STM32 6 IDs, ESP mock C++ syntax, UART/Mesh simulations and UI JS\n'
