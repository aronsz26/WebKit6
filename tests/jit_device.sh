#!/usr/bin/env bash
# runs the jit script tests on a device and compares them with the c-loop shell.
# WEBSIX_DEVICE (ssh target), WEBSIX_DEVICE_DIR (holds websix-js-jit and the c-loop websix-js), sshpass reads
# SSHPASS
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_device="${WEBSIX_DEVICE:?set WEBSIX_DEVICE, for example root@DEVICE_ADDRESS}"
websix_dir="${WEBSIX_DEVICE_DIR:-/var/root/websix-probe}"
websix_cloop="${WEBSIX_DEVICE_CLOOP:-websix-js-cloop}"
websix_ssh=(sshpass -e ssh -o StrictHostKeyChecking=yes -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedKeyTypes=+ssh-rsa)
websix_scp=(sshpass -e scp -O -q -o StrictHostKeyChecking=yes -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedKeyTypes=+ssh-rsa)

for websix_script in features jit-stress jit-regexp ic-stress dfg-properties dfg-soft-float dfg-collections; do
    "${websix_scp[@]}" "${websix_root}/tests/js/${websix_script}.js" "${websix_device}:${websix_dir}/"
    # low thresholds compile almost every function, the default run keeps the concurrent compiler on
    "${websix_ssh[@]}" "${websix_device}" "set -e; cd ${websix_dir} && ./${websix_cloop} ${websix_script}.js > ${websix_script}.cloop 2>&1
        JSC_useJIT=1 JSC_useRegExpJIT=1 JSC_useDFGJIT=1 ./websix-js-jit ${websix_script}.js > ${websix_script}.jit 2>&1
        JSC_useJIT=1 JSC_useRegExpJIT=1 JSC_useDFGJIT=0 JSC_useConcurrentJIT=0 JSC_thresholdForJITAfterWarmUp=5 JSC_thresholdForJITSoon=1 ./websix-js-jit ${websix_script}.js > ${websix_script}.low 2>&1
        JSC_useJIT=1 JSC_useDFGJIT=1 JSC_useConcurrentJIT=0 JSC_thresholdForJITAfterWarmUp=5 JSC_thresholdForJITSoon=1 JSC_thresholdForOptimizeAfterWarmUp=10 JSC_thresholdForOptimizeSoon=5 JSC_reportDFGCompileTimes=1 ./websix-js-jit ${websix_script}.js > ${websix_script}.dfg 2> ${websix_script}.dfg.log
        JSC_useJIT=1 JSC_useDFGJIT=1 JSC_useConcurrentJIT=1 JSC_thresholdForJITAfterWarmUp=5 JSC_thresholdForJITSoon=1 JSC_thresholdForOptimizeAfterWarmUp=10 JSC_thresholdForOptimizeSoon=5 ./websix-js-jit ${websix_script}.js > ${websix_script}.concurrent 2> ${websix_script}.concurrent.log
        cmp ${websix_script}.cloop ${websix_script}.jit
        cmp ${websix_script}.cloop ${websix_script}.low
        cmp ${websix_script}.cloop ${websix_script}.dfg
        cmp ${websix_script}.cloop ${websix_script}.concurrent
        case ${websix_script} in dfg-*) grep -q 'using DFG' ${websix_script}.dfg.log;; esac"
    echo "jit: ${websix_script} matches the c-loop output"
done
