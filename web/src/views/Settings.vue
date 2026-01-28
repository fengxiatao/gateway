<script setup>
import { ref, onMounted } from 'vue'
import { systemApi } from '@/api'

const activeTab = ref('general')
const config = ref({
  gateway_id: 'GW001',
  gateway_name: '智能楼宇网关',
  http_port: 8080,
  ws_port: 8081,
  mqtt_port: 1883
})
const serialPorts = ref([])
const saving = ref(false)

const tabs = [
  { id: 'general', name: '基本设置' },
  { id: 'network', name: '网络配置' },
  { id: 'serial', name: '串口管理' },
  { id: 'security', name: '安全设置' },
]

const fetchConfig = async () => {
  try {
    const res = await systemApi.getConfig()
    if (res.data) {
      config.value = { ...config.value, ...res.data }
    }
  } catch (e) {
    console.error('加载配置失败', e)
  }
}

const fetchSerialPorts = async () => {
  try {
    const res = await systemApi.getSerialPorts()
    serialPorts.value = res.data || []
  } catch (e) {
    // 模拟数据
    serialPorts.value = [
      { name: '/dev/ttyUSB0', description: 'USB-RS485 Converter', in_use: true },
      { name: '/dev/ttyUSB1', description: 'USB-RS485 Converter', in_use: false },
    ]
  }
}

const saveConfig = async () => {
  saving.value = true
  try {
    await systemApi.updateConfig(config.value)
    alert('保存成功')
  } catch (e) {
    alert('保存失败')
  } finally {
    saving.value = false
  }
}

const restartGateway = async () => {
  if (!confirm('确定要重启网关吗？')) return
  
  try {
    await systemApi.restart()
    alert('网关将在5秒后重启')
  } catch (e) {
    alert('重启失败')
  }
}

onMounted(() => {
  fetchConfig()
  fetchSerialPorts()
})
</script>

<template>
  <div class="space-y-6">
    <!-- 选项卡 -->
    <div class="card">
      <div class="flex border-b border-white/5">
        <button 
          v-for="tab in tabs" 
          :key="tab.id"
          @click="activeTab = tab.id"
          :class="[
            'px-6 py-4 text-sm font-medium transition-colors relative',
            activeTab === tab.id 
              ? 'text-primary-400' 
              : 'text-gray-400 hover:text-white'
          ]"
        >
          {{ tab.name }}
          <span 
            v-if="activeTab === tab.id"
            class="absolute bottom-0 left-0 right-0 h-0.5 bg-primary-500"
          ></span>
        </button>
      </div>
      
      <div class="p-6">
        <!-- 基本设置 -->
        <div v-if="activeTab === 'general'" class="space-y-6">
          <div class="grid grid-cols-1 md:grid-cols-2 gap-6">
            <div>
              <label class="block text-sm font-medium text-gray-400 mb-2">网关ID</label>
              <input v-model="config.gateway_id" type="text" class="input" />
            </div>
            <div>
              <label class="block text-sm font-medium text-gray-400 mb-2">网关名称</label>
              <input v-model="config.gateway_name" type="text" class="input" />
            </div>
          </div>
          
          <div class="pt-6 border-t border-white/5">
            <h4 class="text-white font-medium mb-4">危险操作</h4>
            <button @click="restartGateway" class="btn btn-danger">
              重启网关
            </button>
          </div>
        </div>
        
        <!-- 网络配置 -->
        <div v-if="activeTab === 'network'" class="space-y-6">
          <div class="grid grid-cols-1 md:grid-cols-3 gap-6">
            <div>
              <label class="block text-sm font-medium text-gray-400 mb-2">HTTP 端口</label>
              <input v-model.number="config.http_port" type="number" class="input" />
            </div>
            <div>
              <label class="block text-sm font-medium text-gray-400 mb-2">WebSocket 端口</label>
              <input v-model.number="config.ws_port" type="number" class="input" />
            </div>
            <div>
              <label class="block text-sm font-medium text-gray-400 mb-2">MQTT 端口</label>
              <input v-model.number="config.mqtt_port" type="number" class="input" />
            </div>
          </div>
        </div>
        
        <!-- 串口管理 -->
        <div v-if="activeTab === 'serial'" class="space-y-4">
          <div 
            v-for="port in serialPorts" 
            :key="port.name"
            class="flex items-center justify-between p-4 rounded-xl bg-surface-light/30"
          >
            <div class="flex items-center gap-4">
              <div :class="['status-dot', port.in_use ? 'online' : 'offline']"></div>
              <div>
                <p class="text-white font-mono">{{ port.name }}</p>
                <p class="text-sm text-gray-500">{{ port.description }}</p>
              </div>
            </div>
            <span :class="['badge', port.in_use ? 'badge-success' : 'badge-warning']">
              {{ port.in_use ? '使用中' : '空闲' }}
            </span>
          </div>
          
          <div v-if="serialPorts.length === 0" class="text-center py-8 text-gray-500">
            未检测到串口设备
          </div>
        </div>
        
        <!-- 安全设置 -->
        <div v-if="activeTab === 'security'" class="space-y-6">
          <div>
            <label class="block text-sm font-medium text-gray-400 mb-2">当前密码</label>
            <input type="password" class="input" placeholder="输入当前密码" />
          </div>
          <div>
            <label class="block text-sm font-medium text-gray-400 mb-2">新密码</label>
            <input type="password" class="input" placeholder="输入新密码" />
          </div>
          <div>
            <label class="block text-sm font-medium text-gray-400 mb-2">确认新密码</label>
            <input type="password" class="input" placeholder="再次输入新密码" />
          </div>
        </div>
      </div>
    </div>
    
    <!-- 保存按钮 -->
    <div class="flex justify-end">
      <button @click="saveConfig" :disabled="saving" class="btn btn-primary">
        {{ saving ? '保存中...' : '保存配置' }}
      </button>
    </div>
  </div>
</template>
