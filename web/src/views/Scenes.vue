<script setup>
import { ref, onMounted } from 'vue'
import { sceneApi } from '@/api'

const scenes = ref([])
const loading = ref(true)
const showCreateModal = ref(false)

const fetchScenes = async () => {
  try {
    const res = await sceneApi.getList()
    scenes.value = res.data || []
  } catch (e) {
    // 模拟数据
    scenes.value = [
      { 
        id: 'scene_001', 
        name: '上班模式', 
        enabled: true, 
        trigger_type: 'manual',
        description: '开启空调、灯光，打开窗帘'
      },
      { 
        id: 'scene_002', 
        name: '下班模式', 
        enabled: true, 
        trigger_type: 'schedule',
        description: '关闭所有设备，启动安防'
      },
      { 
        id: 'scene_003', 
        name: '会议模式', 
        enabled: false, 
        trigger_type: 'manual',
        description: '调暗灯光，关闭窗帘'
      },
      { 
        id: 'scene_004', 
        name: '门禁联动', 
        enabled: true, 
        trigger_type: 'condition',
        description: '刷卡开门后自动开灯'
      },
    ]
  } finally {
    loading.value = false
  }
}

const executeScene = async (scene) => {
  try {
    await sceneApi.execute(scene.id)
    alert('场景执行成功')
  } catch (e) {
    console.error('执行失败', e)
  }
}

const toggleScene = async (scene) => {
  try {
    await sceneApi.setEnabled(scene.id, !scene.enabled)
    scene.enabled = !scene.enabled
  } catch (e) {
    console.error('切换失败', e)
  }
}

const getTriggerLabel = (type) => {
  const labels = {
    manual: '手动触发',
    schedule: '定时触发',
    condition: '条件触发'
  }
  return labels[type] || type
}

onMounted(fetchScenes)
</script>

<template>
  <div class="space-y-6">
    <!-- 工具栏 -->
    <div class="flex items-center justify-between">
      <h2 class="text-xl font-bold text-white">场景联动</h2>
      <button @click="showCreateModal = true" class="btn btn-primary flex items-center gap-2">
        <svg class="w-5 h-5" fill="none" stroke="currentColor" viewBox="0 0 24 24">
          <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M12 4v16m8-8H4"/>
        </svg>
        创建场景
      </button>
    </div>
    
    <!-- 场景列表 -->
    <div class="grid grid-cols-1 md:grid-cols-2 gap-4">
      <div 
        v-for="scene in scenes" 
        :key="scene.id"
        class="card p-5 animate-fade-in"
      >
        <div class="flex items-start justify-between">
          <div class="flex items-center gap-3">
            <div class="w-12 h-12 rounded-xl bg-gradient-to-br from-primary-500/20 to-accent/20 flex items-center justify-center">
              <svg class="w-6 h-6 text-primary-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
                <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M13 10V3L4 14h7v7l9-11h-7z"/>
              </svg>
            </div>
            <div>
              <h4 class="font-medium text-white">{{ scene.name }}</h4>
              <p class="text-xs text-gray-500">{{ getTriggerLabel(scene.trigger_type) }}</p>
            </div>
          </div>
          
          <!-- 启用开关 -->
          <button 
            @click="toggleScene(scene)"
            :class="[
              'relative w-12 h-6 rounded-full transition-colors',
              scene.enabled ? 'bg-primary-500' : 'bg-surface-light'
            ]"
          >
            <span 
              :class="[
                'absolute top-1 w-4 h-4 rounded-full bg-white transition-transform',
                scene.enabled ? 'translate-x-7' : 'translate-x-1'
              ]"
            ></span>
          </button>
        </div>
        
        <p class="text-sm text-gray-400 mt-3">{{ scene.description }}</p>
        
        <div class="mt-4 pt-4 border-t border-white/5 flex gap-2">
          <button 
            @click="executeScene(scene)"
            :disabled="!scene.enabled"
            class="btn btn-primary flex-1 text-sm"
            :class="{ 'opacity-50 cursor-not-allowed': !scene.enabled }"
          >
            执行场景
          </button>
          <button class="btn btn-secondary text-sm px-3">
            <svg class="w-4 h-4" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                    d="M11 5H6a2 2 0 00-2 2v11a2 2 0 002 2h11a2 2 0 002-2v-5m-1.414-9.414a2 2 0 112.828 2.828L11.828 15H9v-2.828l8.586-8.586z"/>
            </svg>
          </button>
          <button class="btn btn-secondary text-sm px-3">
            <svg class="w-4 h-4" fill="none" stroke="currentColor" viewBox="0 0 24 24">
              <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                    d="M19 7l-.867 12.142A2 2 0 0116.138 21H7.862a2 2 0 01-1.995-1.858L5 7m5 4v6m4-6v6m1-10V4a1 1 0 00-1-1h-4a1 1 0 00-1 1v3M4 7h16"/>
            </svg>
          </button>
        </div>
      </div>
    </div>
    
    <!-- 空状态 -->
    <div v-if="!loading && scenes.length === 0" class="card p-12 text-center">
      <svg class="w-16 h-16 mx-auto text-gray-600" fill="none" stroke="currentColor" viewBox="0 0 24 24">
        <path stroke-linecap="round" stroke-linejoin="round" stroke-width="1" d="M13 10V3L4 14h7v7l9-11h-7z"/>
      </svg>
      <p class="text-gray-500 mt-4">暂无场景</p>
      <button class="btn btn-primary mt-4">创建第一个场景</button>
    </div>
  </div>
</template>
