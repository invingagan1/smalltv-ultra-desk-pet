#!/usr/bin/env bash
# Pushes live Linux CPU, RAM, and temperature to SmallTV Ultra Desk Pet.
# Usage: ./pc_stats.sh [device-ip] [interval-seconds]

TARGET="${1:-192.168.0.126}"
INTERVAL="${2:-3}"

get_cpu() {
  local c1 c2
  c1=($(grep '^cpu ' /proc/stat))
  sleep 0.5
  c2=($(grep '^cpu ' /proc/stat))
  local t1=$((c1[1]+c1[2]+c1[3]+c1[4]+c1[5]+c1[6]+c1[7]))
  local t2=$((c2[1]+c2[2]+c2[3]+c2[4]+c2[5]+c2[6]+c2[7]))
  local i1=${c1[4]}
  local i2=${c2[4]}
  local dt=$((t2 - t1))
  local di=$((i2 - i1))
  if (( dt > 0 )); then
    echo $(( (dt - di) * 100 / dt ))
  else
    echo 0
  fi
}

get_ram() {
  awk '/MemTotal:/{t=$2} /MemAvailable:/{a=$2} END{if(t>0) print int((t-a)*100/t); else print 0}' /proc/meminfo
}

get_temp() {
  local t=0
  for f in /sys/class/thermal/thermal_zone*/temp; do
    if [[ -r "$f" ]]; then
      local v
      v=$(cat "$f" 2>/dev/null || echo 0)
      if (( v > 1000 )); then
        v=$((v / 1000))
      fi
      if (( v > t && v < 120 )); then
        t=$v
      fi
    fi
  done
  echo "$t"
}

echo "Pushing PC stats to http://${TARGET}/api/stats every ${INTERVAL}s (Ctrl+C to stop)..."
while true; do
  CPU=$(get_cpu)
  RAM=$(get_ram)
  TEMP=$(get_temp)
  curl -sS --max-time 3 "http://${TARGET}/api/stats?cpu=${CPU}&ram=${RAM}&temp=${TEMP}" >/dev/null || true
  printf "\rCPU: %3d%% | RAM: %3d%% | TEMP: %3dC" "$CPU" "$RAM" "$TEMP"
  sleep "$INTERVAL"
done
