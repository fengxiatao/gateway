<script setup>
import { ref, onMounted } from 'vue'
import { alarmApi } from '@/api'

const alarms = ref([])
const loading = ref(true)

const fetchAlarms = async () => {
  try {
    const res = await alarmApi.getList()
    alarms.value = res.data || []
  } catch (e) {
    // 模拟数据
    alarms.value = [
      { 
        id: 'alarm_001', 
        device_id: 'camera_001',
        device_name: '监控摄像头',
        level: 'high',
        message: '摄像头离线超过5分钟',
        time: '2026-01-27 10:30:00',
        acknowledged: false
      },
      { 
        id: 'alarm_002', 
        device_id: 'ac_001',
        device_name: '中央空调',
        level: 'medium',
        message: '温度传感器异常',
        time: '2026-01-27 09:15:00',
        acknowledged: false
      },
      { 
        id: 'alarm_003', 
        device_id: 'lock_001',
        device_name: '蓝牙门锁',
        level: 'low',
        message: '电池电量低于20%',
        time: '2026-01-26 18:00:00',
        acknowledged: true
      },
    ]
  } finally {
    loading.value = false
  }
}

const acknowledgeAlarm = async (alarm) => {
  try {
    await alarmApi.acknowledge(alarm.id)
    alarm.acknowledged = true
  } catch (e) {
    alarm.acknowledged = true // 模拟
  }
}

const getLevelClass = (level) => {
  const classes = {
    high: 'bg-red-500',
    medium: 'bg-yellow-500',
    low: 'bg-blue-500'
  }
  return classes[level] || 'bg-gray-500'
}

const getLevelLabel = (level) => {
  const labels = {
    high: '严重',
    medium: '警告',
    low: '提示'
  }
  return labels[level] || level
}

onMounted(fetchAlarms)
</script>

<template>
  <div class="space-y-6">
    <!-- 统计 -->
    <div class="grid grid-cols-3 gap-4">
      <div class="card p-4 text-center">
        <p class="text-3xl font-bold text-red-400">
          {{ alarms.filter(a => a.level === 'high' && !a.acknowledged).length }}
        </p>
        <p class="text-sm text-gray-500 mt-1">严重告警</p>
      </div>
      <div class="card p-4 text-center">
        <p class="text-3xl font-bold text-yellow-400">
          {{ alarms.filter(a => a.level === 'medium' && !a.acknowledged).length }}
        </p>
        <p class="text-sm text-gray-500 mt-1">警告</p>
      </div>
      <div class="card p-4 text-center">
        <p class="text-3xl font-bold text-blue-400">
          {{ alarms.filter(a => a.level === 'low' && !a.acknowledged).length }}
        </p>
        <p class="text-sm text-gray-500 mt-1">提示</p>
      </div>
    </div>
    
    <!-- 告警列表 -->
    <div class="card">
      <div class="card-header">
        <h3 class="text-lg font-semibold text-white">告警列表</h3>
      </div>
      
      <div class="divide-y divide-white/5">
        <div 
          v-for="alarm in alarms" 
          :key="alarm.id"
          :class="[
            'p-4 flex items-start gap-4 transition-colors',
            alarm.acknowledged ? 'opacity-50' : 'hover:bg-white/5'
          ]"
        >
          <!-- 级别指示 -->
          <div :class="['w-1 h-full min-h-[60px] rounded-full', getLevelClass(alarm.level)]"></div>
          
          <!-- 内容 -->
          <div class="flex-1 min-w-0">
            <div class="flex items-center gap-2">
              <span :class="['badge', 
                alarm.level === 'high' ? 'badge-danger' : 
                alarm.level === 'medium' ? 'badge-warning' : 'badge-info'
              ]">
                {{ getLevelLabel(alarm.level) }}
              </span>
              <span v-if="alarm.acknowledged" class="badge bg-gray-500/20 text-gray-400">已确认</span>
            </div>
            
            <p class="text-white mt-2">{{ alarm.message }}</p>
            
            <div class="flex items-center gap-4 mt-2 text-sm text-gray-500">
              <span>{{ alarm.device_name }}</span>
              <span>{{ alarm.time }}</span>
            </div>
          </div>
          
          <!-- 操作 -->
          <div class="flex items-center gap-2">
            <button 
              v-if="!alarm.acknowledged"
              @click="acknowledgeAlarm(alarm)"
              class="btn btn-secondary text-sm"
            >
              确认
            </button>
            <button class="btn btn-secondary text-sm px-3">
              <svg class="w-4 h-4" fill="none" stroke="currentColor" viewBox="0 0 24 24">
                <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                      d="M15 12a3 3 0 11-6 0 3 3 0 016 0z"/>
                <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                      d="M2.458 12C3.732 7.943 7.523 5 12 5c4.478 0 8.268 2.943 9.542 7-1.274 4.057-5.064 7-9.542 7-4.477 0-8.268-2.943-9.542-7z"/>
              </svg>
            </button>
          </div>
        </div>
      </div>
      
      <div v-if="alarms.length === 0" class="p-12 text-center text-gray-500">
        暂无告警
      </div>
    </div>
  </div>
</template>
