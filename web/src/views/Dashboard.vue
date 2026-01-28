<script setup>
import { ref, onMounted } from 'vue'
import { systemApi, deviceApi, alarmApi } from '@/api'

const systemInfo = ref({})
const systemStatus = ref({})
const deviceStats = ref({ total: 0, online: 0, offline: 0, alarm: 0 })
const recentAlarms = ref([])
const loading = ref(true)

const deviceTypes = [
  { type: 'relay', name: '继电器', icon: '⚡', color: 'bg-yellow-500' },
  { type: 'ac', name: '空调', icon: '❄️', color: 'bg-blue-500' },
  { type: 'curtain', name: '窗帘', icon: '🪟', color: 'bg-green-500' },
  { type: 'light', name: '灯光', icon: '💡', color: 'bg-amber-500' },
  { type: 'access', name: '门禁', icon: '🚪', color: 'bg-purple-500' },
  { type: 'lock', name: '门锁', icon: '🔐', color: 'bg-pink-500' },
  { type: 'camera', name: '摄像头', icon: '📹', color: 'bg-red-500' },
]

const fetchData = async () => {
  try {
    const [info, status, devices, alarms] = await Promise.all([
      systemApi.getInfo(),
      systemApi.getStatus(),
      deviceApi.getList(),
      alarmApi.getList({ limit: 5 })
    ])
    
    systemInfo.value = info.data || {}
    systemStatus.value = status.data || {}
    
    // 统计设备状态
    const deviceList = devices.data || []
    deviceStats.value = {
      total: deviceList.length,
      online: deviceList.filter(d => d.status === 'online').length,
      offline: deviceList.filter(d => d.status === 'offline').length,
      alarm: deviceList.filter(d => d.status === 'alarm').length
    }
    
    recentAlarms.value = alarms.data || []
  } catch (e) {
    console.error('加载数据失败', e)
  } finally {
    loading.value = false
  }
}

onMounted(fetchData)
</script>

<template>
  <div class="space-y-6">
    <!-- 统计卡片 -->
    <div class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-4">
      <!-- 设备总数 -->
      <div class="card p-5 animate-fade-in" style="animation-delay: 0ms">
        <div class="flex items-center justify-between">
          <div>
            <p class="text-sm text-gray-400">设备总数</p>
            <p class="text-3xl font-bold text-white mt-1">{{ deviceStats.total }}</p>
          </div>
          <div class="w-12 h-12 rounded-xl bg-primary-500/20 flex items-center justify-center">
            <svg class="w-6 h-6 text-primary-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                    d="M9 3v2m6-2v2M9 19v2m6-2v2M5 9H3m2 6H3m18-6h-2m2 6h-2M7 19h10a2 2 0 002-2V7a2 2 0 00-2-2H7a2 2 0 00-2 2v10a2 2 0 002 2z"/>
            </svg>
          </div>
        </div>
      </div>
      
      <!-- 在线设备 -->
      <div class="card p-5 animate-fade-in" style="animation-delay: 50ms">
        <div class="flex items-center justify-between">
          <div>
            <p class="text-sm text-gray-400">在线设备</p>
            <p class="text-3xl font-bold text-green-400 mt-1">{{ deviceStats.online }}</p>
          </div>
          <div class="w-12 h-12 rounded-xl bg-green-500/20 flex items-center justify-center">
            <svg class="w-6 h-6 text-green-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M5 13l4 4L19 7"/>
            </svg>
          </div>
        </div>
      </div>
      
      <!-- 离线设备 -->
      <div class="card p-5 animate-fade-in" style="animation-delay: 100ms">
        <div class="flex items-center justify-between">
          <div>
            <p class="text-sm text-gray-400">离线设备</p>
            <p class="text-3xl font-bold text-gray-400 mt-1">{{ deviceStats.offline }}</p>
          </div>
          <div class="w-12 h-12 rounded-xl bg-gray-500/20 flex items-center justify-center">
            <svg class="w-6 h-6 text-gray-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                    d="M18.364 18.364A9 9 0 005.636 5.636m12.728 12.728A9 9 0 015.636 5.636m12.728 12.728L5.636 5.636"/>
            </svg>
          </div>
        </div>
      </div>
      
      <!-- 告警设备 -->
      <div class="card p-5 animate-fade-in" style="animation-delay: 150ms">
        <div class="flex items-center justify-between">
          <div>
            <p class="text-sm text-gray-400">告警</p>
            <p class="text-3xl font-bold text-red-400 mt-1">{{ deviceStats.alarm }}</p>
          </div>
          <div class="w-12 h-12 rounded-xl bg-red-500/20 flex items-center justify-center">
            <svg class="w-6 h-6 text-red-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                    d="M12 9v2m0 4h.01m-6.938 4h13.856c1.54 0 2.502-1.667 1.732-3L13.732 4c-.77-1.333-2.694-1.333-3.464 0L3.34 16c-.77 1.333.192 3 1.732 3z"/>
            </svg>
          </div>
        </div>
      </div>
    </div>
    
    <!-- 设备类型概览 -->
    <div class="card animate-fade-in" style="animation-delay: 200ms">
      <div class="card-header">
        <h3 class="text-lg font-semibold text-white">设备类型</h3>
      </div>
      <div class="card-body">
        <div class="grid grid-cols-2 sm:grid-cols-3 md:grid-cols-4 lg:grid-cols-7 gap-4">
          <div 
            v-for="device in deviceTypes" 
            :key="device.type"
            class="flex flex-col items-center p-4 rounded-xl bg-surface-light/30 hover:bg-surface-light/50 transition-colors cursor-pointer"
          >
            <span class="text-3xl mb-2">{{ device.icon }}</span>
            <span class="text-sm text-gray-300">{{ device.name }}</span>
            <span class="text-xs text-gray-500 mt-1">0 台</span>
          </div>
        </div>
      </div>
    </div>
    
    <div class="grid grid-cols-1 lg:grid-cols-2 gap-6">
      <!-- 系统状态 -->
      <div class="card animate-fade-in" style="animation-delay: 250ms">
        <div class="card-header">
          <h3 class="text-lg font-semibold text-white">系统状态</h3>
        </div>
        <div class="card-body space-y-4">
          <!-- CPU -->
          <div>
            <div class="flex justify-between text-sm mb-1">
              <span class="text-gray-400">CPU 使用率</span>
              <span class="text-white">{{ systemStatus.cpu_usage || 0 }}%</span>
            </div>
            <div class="h-2 bg-surface-light rounded-full overflow-hidden">
              <div 
                class="h-full bg-gradient-to-r from-primary-500 to-primary-400 transition-all duration-500"
                :style="{ width: `${systemStatus.cpu_usage || 0}%` }"
              ></div>
            </div>
          </div>
          
          <!-- 内存 -->
          <div>
            <div class="flex justify-between text-sm mb-1">
              <span class="text-gray-400">内存使用率</span>
              <span class="text-white">{{ systemStatus.memory_usage || 0 }}%</span>
            </div>
            <div class="h-2 bg-surface-light rounded-full overflow-hidden">
              <div 
                class="h-full bg-gradient-to-r from-green-500 to-green-400 transition-all duration-500"
                :style="{ width: `${systemStatus.memory_usage || 0}%` }"
              ></div>
            </div>
          </div>
          
          <!-- 磁盘 -->
          <div>
            <div class="flex justify-between text-sm mb-1">
              <span class="text-gray-400">磁盘使用率</span>
              <span class="text-white">{{ systemStatus.disk_usage || 0 }}%</span>
            </div>
            <div class="h-2 bg-surface-light rounded-full overflow-hidden">
              <div 
                class="h-full bg-gradient-to-r from-amber-500 to-amber-400 transition-all duration-500"
                :style="{ width: `${systemStatus.disk_usage || 0}%` }"
              ></div>
            </div>
          </div>
          
          <!-- 运行时间 -->
          <div class="pt-4 border-t border-white/5">
            <div class="flex justify-between text-sm">
              <span class="text-gray-400">网关ID</span>
              <span class="text-white font-mono">{{ systemInfo.gateway_id || 'GW001' }}</span>
            </div>
            <div class="flex justify-between text-sm mt-2">
              <span class="text-gray-400">版本</span>
              <span class="text-white">{{ systemInfo.version || '1.0.0' }}</span>
            </div>
          </div>
        </div>
      </div>
      
      <!-- 最近告警 -->
      <div class="card animate-fade-in" style="animation-delay: 300ms">
        <div class="card-header flex items-center justify-between">
          <h3 class="text-lg font-semibold text-white">最近告警</h3>
          <router-link to="/alarms" class="text-sm text-primary-400 hover:text-primary-300">
            查看全部 →
          </router-link>
        </div>
        <div class="card-body">
          <div v-if="recentAlarms.length === 0" class="text-center py-8 text-gray-500">
            暂无告警
          </div>
          <div v-else class="space-y-3">
            <div 
              v-for="alarm in recentAlarms" 
              :key="alarm.id"
              class="flex items-start gap-3 p-3 rounded-lg bg-surface-light/30"
            >
              <div class="w-2 h-2 rounded-full bg-red-400 mt-2 flex-shrink-0"></div>
              <div class="flex-1 min-w-0">
                <p class="text-sm text-white truncate">{{ alarm.message }}</p>
                <p class="text-xs text-gray-500 mt-1">{{ alarm.device_id }} · {{ alarm.time }}</p>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>
