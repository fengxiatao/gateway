import axios from 'axios'

const api = axios.create({
  baseURL: '/api/v1',
  timeout: 10000,
  headers: {
    'Content-Type': 'application/json'
  }
})

// 请求拦截器
api.interceptors.request.use(
  config => {
    const token = localStorage.getItem('token')
    if (token) {
      config.headers.Authorization = `Bearer ${token}`
    }
    return config
  },
  error => Promise.reject(error)
)

// 响应拦截器
api.interceptors.response.use(
  response => response.data,
  error => {
    if (error.response?.status === 401) {
      localStorage.removeItem('token')
      window.location.href = '/login'
    }
    return Promise.reject(error)
  }
)

// 认证 API
export const authApi = {
  login: (username, password) => api.post('/auth/login', { username, password }),
  logout: () => api.post('/auth/logout'),
  getProfile: () => api.get('/auth/profile'),
}

// 设备 API
export const deviceApi = {
  getList: (params) => api.get('/devices', { params }),
  getById: (id) => api.get(`/devices/${id}`),
  create: (data) => api.post('/devices', data),
  update: (id, data) => api.put(`/devices/${id}`, data),
  delete: (id) => api.delete(`/devices/${id}`),
  getStatus: (id) => api.get(`/devices/${id}/status`),
  control: (id, action, params) => api.post(`/devices/${id}/control`, { action, params }),
  getHistory: (id, params) => api.get(`/devices/${id}/history`, { params }),
}

// 场景 API
export const sceneApi = {
  getList: () => api.get('/scenes'),
  getById: (id) => api.get(`/scenes/${id}`),
  create: (data) => api.post('/scenes', data),
  update: (id, data) => api.put(`/scenes/${id}`, data),
  delete: (id) => api.delete(`/scenes/${id}`),
  execute: (id) => api.post(`/scenes/${id}/execute`),
  setEnabled: (id, enabled) => api.put(`/scenes/${id}/enable`, { enabled }),
}

// 告警 API
export const alarmApi = {
  getList: (params) => api.get('/alarms', { params }),
  getById: (id) => api.get(`/alarms/${id}`),
  acknowledge: (id) => api.put(`/alarms/${id}/ack`),
  delete: (id) => api.delete(`/alarms/${id}`),
}

// 系统 API
export const systemApi = {
  getInfo: () => api.get('/system/info'),
  getStatus: () => api.get('/system/status'),
  getConfig: () => api.get('/system/config'),
  updateConfig: (data) => api.put('/system/config', data),
  restart: () => api.post('/system/restart'),
  getSerialPorts: () => api.get('/serial/ports'),
}

export default api
