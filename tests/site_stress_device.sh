#!/usr/bin/env bash
# loads real sites in websix-render on a device and fails on any crash signal.
# variables: WEBSIX_DEVICE (ssh target), WEBSIX_DEVICE_DIR (render tool, fonts, ca-bundle.crt),
# WEBSIX_DEVICE_RENDER (tool name), WEBSIX_STRESS_SITES (urls), WEBSIX_STRESS_ROUNDS, sshpass reads SSHPASS
set -euo pipefail

websix_device="${WEBSIX_DEVICE:?set WEBSIX_DEVICE, for example root@DEVICE_ADDRESS}"
websix_dir="${WEBSIX_DEVICE_DIR:-/var/root/websix-probe}"
websix_render="${WEBSIX_DEVICE_RENDER:-websix-render.t}"
websix_rounds="${WEBSIX_STRESS_ROUNDS:-2}"
websix_sites="${WEBSIX_STRESS_SITES:-https://ru.wikipedia.org/wiki/Яблоко https://habr.com/ru/articles/ https://github.com/ https://vk.com/ https://www.reddit.com/ https://news.ycombinator.com/ https://pikabu.ru/ https://lenta.ru/ https://gemini.google.com/ https://developer.mozilla.org/ru/ https://www.youtube.com/}"
websix_ssh=(sshpass -e ssh -o StrictHostKeyChecking=no -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedKeyTypes=+ssh-rsa -o LogLevel=ERROR -o ServerAliveInterval=15 -o ServerAliveCountMax=4)

failures=0
lost=0
runs=0
for ((round = 1; round <= websix_rounds; round++)); do
    for site in ${websix_sites}; do
        runs=$((runs + 1))
        # the page is rendered with the default timeouts, a hung host ends the run by itself
        log="$("${websix_ssh[@]}" "${websix_device}" "cd ${websix_dir} && WEBSIX_RENDER_SETTLE_MS=1500 ./${websix_render} fonts ca-bundle.crt '${site}' stress.png 320 480 2>&1" || true)"
        if grep -q "crash signal" <<<"${log}"; then
            failures=$((failures + 1))
            echo "crash: round ${round} ${site}"
            grep -E "crash signal|pc=" <<<"${log}" | head -2
        elif ! grep -q "websix-render: timing" <<<"${log}"; then
            # a dropped wifi link ends the run without a verdict, that is not a pass
            lost=$((lost + 1))
            echo "lost: round ${round} ${site}"
        else
            echo "ok: round ${round} ${site}"
        fi
    done
done
echo "${runs} runs, ${failures} crashes, ${lost} without a result"
[[ "${failures}" -eq 0 && "${lost}" -eq 0 ]]
