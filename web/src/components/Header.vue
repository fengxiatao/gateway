<script setup>
import { ref, computed } from 'vue'
import { useRoute, useRouter } from 'vue-router'
import { useWebSocket } from '@/composables/useWebSocket'

const route = useRoute()
const router = useRouter()
const { connected, reconnect } = useWebSocket()

const showUserMenu = ref(false)

const pageTitle = computed(() => {
  const titles = {
    'Dashboard': '仪表盘',
    'Devices': '设备管理',
    'DeviceDetail': '设备详情',
    'Scenes': '场景联动',
    'Alarms': '告警中心',
    'Settings': '系统设置',
  }
  return titles[route.name] || ''
})

const logout = () => {
  localStorage.removeItem('token')
  router.push('/login')
}
</script>

<template>
  <header class="h-16 bg-surface-dark/30 backdrop-blur-xl border-b border-white/5 flex items-center justify-between px-6">
    <!-- 左侧：页面标题 -->
    <div class="flex items-center gap-4">
      <h2 class="text-lg font-semibold text-white">{{ pageTitle }}</h2>
    </div>
    
    <!-- 右侧：状态和用户 -->
    <div class="flex items-center gap-4">
      <!-- 连接状态 -->
      <div class="flex items-center gap-2 px-3 py-1.5 rounded-lg bg-surface/50">
        <div :class="['status-dot', connected ? 'online' : 'offline']"></div>
        <span class="text-sm" :class="connected ? 'text-green-400' : 'text-gray-500'">
          {{ connected ? '已连接' : '已断开' }}
        </span>
        <button 
          v-if="!connected"
          @click="reconnect"
          class="ml-2 text-xs text-primary-400 hover:text-primary-300"
        >
          重连
        </button>
      </div>
      
      <!-- 通知按钮 -->
      <button class="relative p-2 rounded-lg hover:bg-white/5 transition-colors">
        <svg class="w-5 h-5 text-gray-400" fill="none" stroke="currentColor" viewBox="0 0 24 24">
          <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" 
                d="M15 17h5l-1.405-1.405A2.032 2.032 0 0118 14.158V11a6.002 6.002 0 00-4-5.659V5a2 2 0 10-4 0v.341C7.67 6.165 6 8.388 6 11v3.159c0 .538-.214 1.055-.595 1.436L4 17h5m6 0v1a3 3 0 11-6 0v-1m6 0H9"/>
        </svg>
        <span class="absolute top-1 right-1 w-2 h-2 rounded-full bg-red-500"></span>
      </button>
      
      <!-- 用户菜单 -->
      <div class="relative">
        <button 
          @click="showUserMenu = !showUserMenu"
          class="flex items-center gap-2 px-3 py-1.5 rounded-lg hover:bg-white/5 transition-colors"
        >
          <div class="w-8 h-8 rounded-full bg-gradient-to-br from-primary-400 to-accent flex items-center justify-center">
            <span class="text-white text-sm font-medium">A</span>
          </div>
          <span class="text-sm text-gray-300">Admin</span>
          <svg class="w-4 h-4 text-gray-500" fill="none" stroke="currentColor" viewBox="0 0 24 24">
            <path stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M19 9l-7 7-7-7"/>
          </svg>
        </button>
        
        <!-- 下拉菜单 -->
        <Transition
          enter-active-class="transition ease-out duration-100"
          enter-from-class="transform opacity-0 scale-95"
          enter-to-class="transform opacity-100 scale-100"
          leave-active-class="transition ease-in duration-75"
          leave-from-class="transform opacity-100 scale-100"
          leave-to-class="transform opacity-0 scale-95"
        >
          <div 
            v-if="showUserMenu"
            class="absolute right-0 mt-2 w-48 bg-surface border border-white/10 rounded-xl shadow-xl py-1 z-50"
          >
            <button 
              @click="showUserMenu = false"
              class="w-full px-4 py-2 text-left text-sm text-gray-300 hover:bg-white/5"
            >
              个人设置
            </button>
            <button 
              @click="logout"
              class="w-full px-4 py-2 text-left text-sm text-red-400 hover:bg-white/5"
            >
              退出登录
            </button>
          </div>
        </Transition>
      </div>
    </div>
  </header>
</template>
