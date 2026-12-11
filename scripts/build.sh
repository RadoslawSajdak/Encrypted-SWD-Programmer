#!/bin/bash

PRISTINE_FLAG=""

while getopts "p" opt; do
  case "$opt" in
    p)
      PRISTINE_FLAG="-p"
      ;;
    \?)
      echo "Invalid options: -$OPTARG" >&2
      echo "Usage: $0 [-p]" >&2
      exit 1
      ;;
  esac
done

west build $PRISTINE_FLAG -b nrf54lm20dk/nrf54lm20b/cpuapp