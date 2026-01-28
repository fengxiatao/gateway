<script setup>
import { computed } from 'vue'
import { useRoute } from 'vue-router'
import Sidebar from '@/components/Sidebar.vue'
import Header from '@/components/Header.vue'

const route = useRoute()

const showLayout = computed(() => {
  return route.name !== 'Login'
})
</script>

<template>
  <div class="min-h-screen">
    <!-- 登录页面 -->
    <template v-if="!showLayout">
      <router-view v-slot="{ Component }">
        <transition name="page" mode="out-in">
          <component :is="Component" />
        </transition>
      </router-view>
    </template>
    
    <!-- 主布局 -->
    <template v-else>
      <div class="flex h-screen overflow-hidden">
        <!-- 侧边栏 -->
        <Sidebar />
        
        <!-- 主内容区 -->
        <div class="flex-1 flex flex-col overflow-hidden">
          <!-- 顶部栏 -->
          <Header />
          
          <!-- 页面内容 -->
          <main class="flex-1 overflow-y-auto p-6">
            <router-view v-slot="{ Component }">
              <transition name="page" mode="out-in">
                <component :is="Component" />
              </transition>
            </router-view>
          </main>
        </div>
      </div>
    </template>
  </div>
</template>
