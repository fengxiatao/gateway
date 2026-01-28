<script setup>
import { ref, onMounted } from 'vue'
import { useRoute, useRouter } from 'vue-router'
import { deviceApi } from '@/api'

const route = useRoute()
const router = useRouter()
const device = ref(null)
const status = ref({})
const loading = ref(true)

const fetchDevice = async () => {
  try {
    const [deviceRes, statusRes] = await Promise.all([
      deviceApi.getById(route.params.id),
      deviceApi.getStatus(route.params.id)
    ])
    device.value = deviceRes.data
    status.value = statusRes.data
  } catch (e) {
    // 模拟数据
    device.value = {
      id: route.params.id,
      name: '测试设备',
      type: 'relay',
      status: 'online',
      location: '1楼大厅',
      config: {
        address: 1,
        baudRate: 9600,
        port: '/dev/ttyUSB0'
      }
    }
    status.value = {
      channels: [
        { id: 1, name: '通道1', state: true },
        { id: 2, name: '通道2', state: false },
        { id: 3, name: '通道3', state: true },
        { id: 4, name: '通道4', state: false },
      ]
    }
  } finally {
    loading.value = false
  }
}

const controlChannel = async (channelId, state) => {
  try {
    await deviceApi.control(device.value.id, 'setChannel', { channel: channelId, state })
    // 更新本地状态
    const channel = status.value.channels.find(c => c.id === channelId)
    if (channel) channel.state = state
  } catch (e) {
    console.error('控制失败', e)
  }
}

const goBack = () => {
  router.push('/devices')
}

onMounted(fetchDevice)
</script>

<template>
  <div class="space-y-6">
    <!-- 返回按钮 -->
    <button @click="goBack" class="flex items-center gap-2 text-gray-400 hover:text-white transition-colors">
      <svg class="w-5 h-5" fill="none" stroke="currentColor" viewBox="0 0 24 24">
        <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M15 19l-7-7 7-7"/>
      </svg>
      返回设备列表
    </button>
    
    <div v-if="loading" class="flex items-center justify-center py-20">
      <svg class="animate-spin w-8 h-8 text-primary-500" fill="none" viewBox="0 0 24 24">
        <circle class="opacity-25" cx="12" cy="12" r="10" stroke="currentColor" stroke-width="4"></circle>
        <path class="opacity-75" fill="currentColor" d="M4 12a8 8 0 018-8V0C5.373 0 0 5.373 0 12h4z"></path>
      </svg>
    </div>
    
    <template v-else-if="device">
      <!-- 设备信息 -->
      <div class="card">
        <div class="card-header flex items-center justify-between">
          <div class="flex items-center gap-4">
            <div class="w-14 h-14 rounded-xl bg-primary-500/20 flex items-center justify-center text-3xl">
              ⚡
            </div>
            <div>
              <h2 class="text-xl font-bold text-white">{{ device.name }}</h2>
              <p class="text-sm text-gray-500 font-mono">{{ device.id }}</p>
            </div>
          </div>
          <span :class="[
            'badge',
            device.status === 'online' ? 'badge-success' : 'badge-danger'
          ]">
            {{ device.status === 'online' ? '在线' : '离线' }}
          </span>
        </div>
        
        <div class="card-body grid grid-cols-2 md:grid-cols-4 gap-4">
          <div>
            <p class="text-sm text-gray-500">设备类型</p>
            <p class="text-white mt-1">继电器</p>
          </div>
          <div>
            <p class="text-sm text-gray-500">位置</p>
            <p class="text-white mt-1">{{ device.location }}</p>
          </div>
          <div>
            <p class="text-sm text-gray-500">通信端口</p>
            <p class="text-white mt-1 font-mono">{{ device.config?.port || '/dev/ttyUSB0' }}</p>
          </div>
          <div>
            <p class="text-sm text-gray-500">从站地址</p>
            <p class="text-white mt-1">{{ device.config?.address || 1 }}</p>
          </div>
        </div>
      </div>
      
      <!-- 通道控制 (继电器) -->
      <div class="card">
        <div class="card-header">
          <h3 class="text-lg font-semibold text-white">通道控制</h3>
        </div>
        <div class="card-body">
          <div class="grid grid-cols-2 md:grid-cols-4 gap-4">
            <div 
              v-for="channel in status.channels" 
              :key="channel.id"
              class="p-4 rounded-xl bg-surface-light/30 border border-white/5"
            >
              <div class="flex items-center justify-between mb-3">
                <span class="text-white font-medium">{{ channel.name }}</span>
                <div :class="['status-dot', channel.state ? 'online' : 'offline']"></div>
              </div>
              
              <div class="flex gap-2">
                <button 
                  @click="controlChannel(channel.id, true)"
                  :class="[
                    'btn flex-1 text-sm py-1.5',
                    channel.state ? 'btn-primary' : 'btn-secondary'
                  ]"
                >
                  开启
                </button>
                <button 
                  @click="controlChannel(channel.id, false)"
                  :class="[
                    'btn flex-1 text-sm py-1.5',
                    !channel.state ? 'btn-danger' : 'btn-secondary'
                  ]"
                >
                  关闭
                </button>
              </div>
            </div>
          </div>
        </div>
      </div>
      
      <!-- 操作按钮 -->
      <div class="flex gap-4">
        <button class="btn btn-secondary">编辑配置</button>
        <button class="btn btn-danger">删除设备</button>
      </div>
    </template>
  </div>
</template>
