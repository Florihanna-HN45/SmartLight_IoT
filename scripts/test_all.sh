#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python tests/integration_check.py
node --test tests/web_model.test.mjs
node --check firebase_web/public/app.js
node --check firebase_web/public/model.mjs
g++ -std=c++17 -Wall -Wextra -Werror -Iesp32_platformio/include tests/scheduler_core_test.cpp -o /tmp/scada4_schedule
/tmp/scada4_schedule
for id in 0 1 2 3 4 5; do
  gcc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -DAPP_NODE_ID="$id" -DAPP_VREF_CAL_VALUE=1500 \
    -Itests/stm32_gateway_original/mock -Istm32_cubeide/Core_Inc -fsyntax-only \
    stm32_cubeide/Core_Src/app.c stm32_cubeide/Core_Src/gateway_uart.c
done
for t in test_mesh test_cmd_reordering test_recovery test_loss_stress; do
 gcc -std=c11 -O1 -Istm32_cubeide/Core_Inc stm32_cubeide/Core_Src/mesh_core.c "tests/stm32_gateway_original/$t.c" -o "/tmp/scada4_$t"
 "/tmp/scada4_$t"
done
gcc -std=c11 -Wall -Wextra -Werror -DAPP_NODE_ID=0 -Itests/stm32_gateway_original/mock -Istm32_cubeide/Core_Inc \
 stm32_cubeide/Core_Src/gateway_uart.c tests/stm32_gateway_original/test_gateway_uart.c -o /tmp/scada4_uart
/tmp/scada4_uart
printf '\nALL OFFLINE TESTS PASSED. Hardware acceptance still required.\n'
