#!/usr/bin/env bash
# Pushes live Linux CPU, RAM, temperature, and battery info to SmallTV Ultra Desk Pet.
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

get_battery() {
  local bat_dir=""
  for d in /sys/class/power_supply/BAT*; do
    if [[ -d "$d" ]]; then
      bat_dir="$d"
      break
    fi
  done
  if [[ -z "$bat_dir" ]]; then
    echo "-1 -1 -1"
    return
  fi

  local pct=-1 health=-1 limit=-1
  [[ -r "$bat_dir/capacity" ]] && pct=$(cat "$bat_dir/capacity" 2>/dev/null || echo -1)
  [[ -r "$bat_dir/charge_control_end_threshold" ]] && limit=$(cat "$bat_dir/charge_control_end_threshold" 2>/dev/null || echo -1)

  local full=0 design=0
  if [[ -r "$bat_dir/energy_full" && -r "$bat_dir/energy_full_design" ]]; then
    full=$(cat "$bat_dir/energy_full" 2>/dev/null || echo 0)
    design=$(cat "$bat_dir/energy_full_design" 2>/dev/null || echo 0)
  elif [[ -r "$bat_dir/charge_full" && -r "$bat_dir/charge_full_design" ]]; then
    full=$(cat "$bat_dir/charge_full" 2>/dev/null || echo 0)
    design=$(cat "$bat_dir/charge_full_design" 2>/dev/null || echo 0)
  fi
  if (( design > 0 )); then
    health=$(( full * 100 / design ))
  fi

  echo "$pct $health $limit"
}

echo "Pushing PC + battery stats to http://${TARGET}/api/stats every ${INTERVAL}s (Ctrl+C to stop)..."
while true; do
  CPU=$(get_cpu)
  RAM=$(get_ram)
  TEMP=$(get_temp)
  read -r BAT_PCT BAT_HEALTH BAT_LIMIT <<< "$(get_battery)"
  curl -sS --max-time 3 "http://${TARGET}/api/stats?cpu=${CPU}&ram=${RAM}&temp=${TEMP}&bat=${BAT_PCT}&batHealth=${BAT_HEALTH}&batLimit=${BAT_LIMIT}" >/dev/null || true
  printf "\rCPU: %3d%% | RAM: %3d%% | TEMP: %3dC | BAT: %3d%% (H:%3d%% L:%3d%%)" "$CPU" "$RAM" "$TEMP" "$BAT_PCT" "$BAT_HEALTH" "$BAT_LIMIT"
  sleep "$INTERVAL"
done
