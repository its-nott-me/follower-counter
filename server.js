// server.js
const express = require('express');
const jwt = require('jsonwebtoken');
const axios = require('axios');
const app = express();
const morgan = require('morgan');
require('dotenv').config();

// Configuration
const PORT = 3000;
const JWT_SECRET = process.env.JWT_SECRET;
const DEVICE_SECRET = process.env.DEVICE_SECRET;

// BlastUp API Configuration
const BLASTUP_TOKEN = process.env.BLASTUP_TOKEN;
const BLASTUP_COOKIES = process.env.BLASTUP_COOKIES;

// Default Instagram username (can be overridden per device)
const DEFAULT_USERNAME = process.env.DEFAULT_USERNAME;

app.use(express.json());
app.use(morgan('dev'));
// Store device configurations
const deviceConfigs = new Map();

// One-time setup endpoint for ESP8266
app.post('/setup', (req, res) => {
  const { deviceId, setupSecret, username } = req.body;
  
  if (!DEVICE_SECRET || setupSecret !== DEVICE_SECRET) {
    return res.status(401).json({ error: 'Invalid setup secret' });
  }
  
  console.log(`Setting up device: ${deviceId} with username: ${username}`);

  // Store device configuration
  deviceConfigs.set(deviceId, {
    username: username || DEFAULT_USERNAME
  });
  
  // Generate JWT token for the device
  const token = jwt.sign(
    { deviceId, type: 'esp8266' },
    JWT_SECRET,
    { expiresIn: '365d' } // Long-lived token
  );
  
  res.json({ token });
});

// Middleware to verify JWT
const authenticateToken = (req, res, next) => {
  const authHeader = req.headers['authorization'];
  const token = authHeader && authHeader.split(' ')[1];
  
  if (!token) {
    return res.status(401).json({ error: 'Access token required' });
  }
  
  jwt.verify(token, JWT_SECRET, (err, device) => {
    if (err) {
      return res.status(403).json({ error: 'Invalid token' });
    }
    req.device = device;
    next();
  });
};

// Main data endpoint - Instagram follower count
app.get('/data', authenticateToken, async (req, res) => {
  try {
    const deviceConfig = deviceConfigs.get(req.device.deviceId);
    const username = req.query.username || deviceConfig?.username || DEFAULT_USERNAME;

    if (!deviceConfig) {
      return res.status(400).json({ error: 'Device not configured' });
    }

    const data = JSON.stringify({
      "_token": BLASTUP_TOKEN,
      "username": username
    });

    const config = {
      method: 'post',
      maxBodyLength: Infinity,
      url: 'https://blastup.com/instagram-follower-count',
      headers: { 
        'accept': '*/*', 
        'accept-language': 'en-US,en;q=0.9,kn;q=0.8', 
        'content-type': 'application/json', 
        'origin': 'https://blastup.com', 
        'priority': 'u=1, i', 
        'referer': 'https://blastup.com/instagram-follower-count?uncover.ai', 
        'sec-ch-ua': '"Google Chrome";v="137", "Chromium";v="137", "Not/A)Brand";v="24"', 
        'sec-ch-ua-mobile': '?1', 
        'sec-ch-ua-platform': '"Android"', 
        'sec-fetch-dest': 'empty', 
        'sec-fetch-mode': 'cors', 
        'sec-fetch-site': 'same-origin', 
        'user-agent': 'Mozilla/5.0 (Linux; Android 6.0; Nexus 5 Build/MRA58N) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/137.0.0.0 Mobile Safari/537.36', 
        'Cookie': BLASTUP_COOKIES
      },
      data: data,
      timeout: 8000 // 8 second timeout
    };

    const response = await axios.request(config);
    
    // Extract only necessary data for ESP8266
    const responseData = response.data;

    // An unavailable count must never drive the physical display to zero.
    const raw = responseData?.followers;
    if (!(typeof raw === 'string' || Number.isSafeInteger(raw)) ||
        !/^(?:[0-9]+|[0-9]{1,3}(?:,[0-9]{3})+)$/.test(String(raw))) {
      return res.status(502).json({ error: 'Invalid follower count' });
    }
    const digits = String(raw).replaceAll(',', '').replace(/^0+(?=\d)/, '');
    const capacity = Number(req.query.capacity);
    if (Number.isInteger(capacity) && capacity >= 1 && capacity <= 16) {
      const overflow = digits.length > capacity;
      if (overflow && !deviceConfig.overflow) {
        console.warn('Display overflow', req.device.deviceId, { capacity, required: digits.length });
      }
      Object.assign(deviceConfig, { capacity, overflow, required: digits.length });
    }
    const simplifiedResponse = {
      success: true,
      username: username,
      followers: raw,
      digits,
      // timestamp: Date.now()
    };
    console.log(simplifiedResponse)
    res.json(simplifiedResponse);
    
  } catch (error) {
    console.error('API call failed:', error.message);
    
    // Check if it's a cookie/token expiration issue
    if (error.response && error.response.status === 401) {
      res.status(500).json({ 
        success: false, 
        error: 'API authentication failed - cookies may need updating' 
      });
    } else {
      res.status(500).json({ 
        success: false, 
        error: 'Failed to fetch follower count' 
      });
    }
  }
});

// Update username endpoint
app.put('/update-username', authenticateToken, (req, res) => {
  const { username } = req.body;
  const deviceId = req.device.deviceId;
  
  if (!username) {
    return res.status(400).json({ error: 'Username required' });
  }
  
  deviceConfigs.set(deviceId, { username });
  res.json({ success: true, message: 'Username updated' });
});

// Health check endpoint
app.get('/health', (req, res) => {
  res.json({ status: 'ok' });
});

app.listen(PORT, () => {
  console.log(`Server running on port ${PORT}`);
});
