import { ref, onMounted, onUnmounted } from 'vue'

const connected = ref(false)
const messages = ref([])
let ws = null
let reconnectTimer = null

export function useWebSocket() {
  const connect = () => {
    if (ws && ws.readyState === WebSocket.OPEN) return
    
    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:'
    const wsUrl = `${protocol}//${window.location.hostname}:8081`
    
    ws = new WebSocket(wsUrl)
    
    ws.onopen = () => {
      connected.value = true
      console.log('WebSocket 已连接')
      
      // 发送认证
      const token = localStorage.getItem('token')
      if (token) {
        ws.send(JSON.stringify({
          type: 'auth',
          token: token
        }))
      }
    }
    
    ws.onmessage = (event) => {
      try {
        const data = JSON.parse(event.data)
        messages.value.push(data)
        
        // 限制消息数量
        if (messages.value.length > 100) {
          messages.value.shift()
        }
      } catch (e) {
        console.error('WebSocket 消息解析失败', e)
      }
    }
    
    ws.onclose = () => {
      connected.value = false
      console.log('WebSocket 已断开')
      
      // 自动重连
      if (!reconnectTimer) {
        reconnectTimer = setTimeout(() => {
          reconnectTimer = null
          connect()
        }, 5000)
      }
    }
    
    ws.onerror = (error) => {
      console.error('WebSocket 错误', error)
    }
  }
  
  const disconnect = () => {
    if (reconnectTimer) {
      clearTimeout(reconnectTimer)
      reconnectTimer = null
    }
    if (ws) {
      ws.close()
      ws = null
    }
  }
  
  const send = (message) => {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(typeof message === 'string' ? message : JSON.stringify(message))
    }
  }
  
  const subscribe = (topic) => {
    send({ type: 'subscribe', topic })
  }
  
  const unsubscribe = (topic) => {
    send({ type: 'unsubscribe', topic })
  }
  
  const reconnect = () => {
    disconnect()
    connect()
  }
  
  onMounted(() => {
    if (localStorage.getItem('token')) {
      connect()
    }
  })
  
  onUnmounted(() => {
    // 不要在组件卸载时断开，保持全局连接
  })
  
  return {
    connected,
    messages,
    connect,
    disconnect,
    reconnect,
    send,
    subscribe,
    unsubscribe
  }
}
