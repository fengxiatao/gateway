<script setup>
import { ref, computed, onMounted } from 'vue'
import { useRouter } from 'vue-router'
import { deviceApi } from '@/api'

const router = useRouter()
const devices = ref([])
const loading = ref(true)
const searchQuery = ref('')
const filterType = ref('')
const filterStatus = ref('')

const deviceTypeMap = {
  relay: { name: '继电器', icon: '⚡' },
  ac: { name: '空调', icon: '❄️' },
  curtain: { name: '窗帘', icon: '🪟' },
  light: { name: '灯光', icon: '💡' },
  access: { name: '门禁', icon: '🚪' },
  lock: { name: '门锁', icon: '🔐' },
  camera: { name: '摄像头', icon: '📹' },
}

const filteredDevices = computed(() => {
  return devices.value.filter(device => {
    const matchSearch = !searchQuery.value || 
      device.name.toLowerCase().includes(searchQuery.value.toLowerCase()) ||
      device.id.toLowerCase().includes(searchQuery.value.toLowerCase())
    const matchType = !filterType.value || device.type === filterType.value
    const matchStatus = !filterStatus.value || device.status === filterStatus.value
    return matchSearch && matchType && matchStatus
  })
})

const fetchDevices = async () => {
  try {
    const res = await deviceApi.getList()
    devices.value = res.data || []
  } catch (e) {
    console.error('加载设备列表失败', e)
    // 模拟数据
    devices.value = [
      { id: 'relay_001', name: '1号继电器', type: 'relay', status: 'online', location: '1楼大厅' },
      { id: 'ac_001', name: '中央空调', type: 'ac', status: 'online', location: '1楼大厅' },
      { id: 'curtain_001', name: '电动窗帘', type: 'curtain', status: 'online', location: '会议室' },
      { id: 'light_001', name: '智能灯组', type: 'light', status: 'offline', location: '2楼走廊' },
      { id: 'access_001', name: '人脸门禁', type: 'access', status: 'online', location: '主入口' },
      { id: 'lock_001', name: '蓝牙门锁', type: 'lock', status: 'online', location: '办公室' },
      { id: 'camera_001', name: '监控摄像头', type: 'camera', status: 'alarm', location: '停车场' },
    ]
  } finally {
    loading.value = false
  }
}

const viewDetail = (device) => {
  router.push(`/devices/${device.id}`)
}

const controlDevice = async (device, action) => {
  try {
    await deviceApi.control(device.id, action, {})
  } catch (e) {
    console.error('控制设备失败', e)
  }
}

onMounted(fetchDevices)
</script>

<template>
  <div class="space-y-6">
    <!-- 工具栏 -->
    <div class="card p-4">
      <div class="flex flex-wrap items-center gap-4">
        <!-- 搜索 -->
        <div class="flex-1 min-w-[200px]">
          <input 
            v-model="searchQuery"
            type="text"
            class="input"
            placeholder="搜索设备名称或ID..."
          />
        </div>
        
        <!-- 类型筛选 -->
        <select v-model="filterType" class="input w-auto">
          <option value="">所有类型</option>
          <option v-for="(info, type) in deviceTypeMap" :key="type" :value="type">
            {{ info.icon }} {{ info.name }}
          </option>
        </select>
        
        <!-- 状态筛选 -->
        <select v-model="filterStatus" class="input w-auto">
          <option value="">所有状态</option>
          <option value="online">在线</option>
          <option value="offline">离线</option>
          <option value="alarm">告警</option>
        </select>
        
        <!-- 添加设备 -->
        <button class="btn btn-primary flex items-center gap-2">
          <svg class="w-5 h-5" fill="none" stroke="currentColor" viewBox="0 0 24 24">
            <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M12 4v16m8-8H4"/>
          </svg>
          添加设备
        </button>
      </div>
    </div>
    
    <!-- 设备列表 -->
    <div class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-3 gap-4">
      <div 
        v-for="device in filteredDevices" 
        :key="device.id"
        class="card p-5 hover:border-primary-500/30 transition-all cursor-pointer animate-fade-in"
        @click="viewDetail(device)"
      >
        <div class="flex items-start justify-between">
          <div class="flex items-center gap-3">
            <div class="w-12 h-12 rounded-xl bg-surface-light flex items-center justify-center text-2xl">
              {{ deviceTypeMap[device.type]?.icon || '📦' }}
            </div>
            <div>
              <h4 class="font-medium text-white">{{ device.name }}</h4>
              <p class="text-xs text-gray-500 font-mono">{{ device.id }}</p>
            </div>
          </div>
          
          <span :class="[
            'badge',
            device.status === 'online' ? 'badge-success' : 
            device.status === 'alarm' ? 'badge-danger' : 'badge-warning'
          ]">
            {{ device.status === 'online' ? '在线' : device.status === 'alarm' ? '告警' : '离线' }}
          </span>
        </div>
        
        <div class="mt-4 pt-4 border-t border-white/5">
          <div class="flex items-center justify-between text-sm">
            <span class="text-gray-500">
              <svg class="w-4 h-4 inline mr-1" fill="none" stroke="currentColor" viewBox="0 0 24 24">
                <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                      d="M17.657 16.657L13.414 20.9a1.998 1.998 0 01-2.827 0l-4.244-4.243a8 8 0 1111.314 0z"/>
              </svg>
              {{ device.location }}
            </span>
            <span class="text-gray-500">{{ deviceTypeMap[device.type]?.name }}</span>
          </div>
        </div>
        
        <!-- 快捷操作 -->
        <div class="mt-4 flex gap-2" @click.stop>
          <button 
            v-if="device.type === 'relay' || device.type === 'light'"
            @click="controlDevice(device, 'toggle')"
            class="btn btn-secondary flex-1 text-sm py-1.5"
          >
            开关
          </button>
          <button 
            v-if="device.type === 'ac'"
            @click="controlDevice(device, 'toggle')"
            class="btn btn-secondary flex-1 text-sm py-1.5"
          >
            开/关
          </button>
          <button 
            v-if="device.type === 'curtain'"
            @click="controlDevice(device, 'open')"
            class="btn btn-secondary flex-1 text-sm py-1.5"
          >
            开启
          </button>
          <button 
            v-if="device.type === 'curtain'"
            @click="controlDevice(device, 'close')"
            class="btn btn-secondary flex-1 text-sm py-1.5"
          >
            关闭
          </button>
          <button 
            v-if="device.type === 'lock'"
            @click="controlDevice(device, 'unlock')"
            class="btn btn-secondary flex-1 text-sm py-1.5"
          >
            开锁
          </button>
        </div>
      </div>
    </div>
    
    <!-- 空状态 -->
    <div v-if="!loading && filteredDevices.length === 0" class="card p-12 text-center">
      <svg class="w-16 h-16 mx-auto text-gray-600" fill="none" stroke="currentColor" viewBox="0 0 24 24">
        <path stroke-linecap="round" stroke-linejoin="round" stroke-width="1" 
              d="M9 3v2m6-2v2M9 19v2m6-2v2M5 9H3m2 6H3m18-6h-2m2 6h-2M7 19h10a2 2 0 002-2V7a2 2 0 00-2-2H7a2 2 0 00-2 2v10a2 2 0 002 2z"/>
      </svg>
      <p class="text-gray-500 mt-4">暂无设备</p>
      <button class="btn btn-primary mt-4">添加第一个设备</button>
    </div>
  </div>
</template>
