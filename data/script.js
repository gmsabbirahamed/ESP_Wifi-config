class WiFiConfig {
    constructor() {
        this.scanBtn = document.getElementById('scanBtn');
        this.wifiList = document.getElementById('wifiList');
        this.wifiForm = document.getElementById('wifiForm');
        this.scanStatus = document.getElementById('scanStatus');
        this.message = document.getElementById('message');
        
        this.init();
    }

    init() {
        this.scanBtn.addEventListener('click', () => this.scanNetworks());
        this.wifiForm.addEventListener('submit', (e) => this.handleSubmit(e));
        this.scanNetworks();
    }

    async scanNetworks() {
        this.setLoading(true);
        this.scanStatus.textContent = 'Scanning...';
        
        try {
            const response = await fetch('/scan');
            const networks = await response.json();
            this.displayNetworks(networks);
            this.scanStatus.textContent = `Found ${networks.length} networks`;
        } catch (error) {
            console.error('Scan failed:', error);
            this.scanStatus.textContent = 'Scan failed';
            this.showMessage('Scan failed. Please try again.', 'error');
        } finally {
            this.setLoading(false);
        }
    }

    displayNetworks(networks) {
        this.wifiList.innerHTML = '';
        
        if (networks.length === 0) {
            this.wifiList.innerHTML = '<div class="wifi-item">No networks found</div>';
            return;
        }

        networks.forEach(network => {
            const item = document.createElement('div');
            item.className = 'wifi-item';
            item.innerHTML = this.createNetworkHTML(network);
            item.addEventListener('click', () => this.selectNetwork(network));
            this.wifiList.appendChild(item);
        });
    }

    createNetworkHTML(network) {
        const signalClass = this.getSignalStrengthClass(network.rssi);
        const signalText = this.getSignalStrengthText(network.rssi);
        const security = network.encryption ? 'WPA/WPA2' : 'Open';
        
        return `
            <div class="wifi-info">
                <div class="wifi-ssid">${this.escapeHTML(network.ssid)}</div>
                <div class="wifi-details">
                    <span>${security}</span>
                    <span class="signal-strength ${signalClass}">${signalText} (${network.rssi} dBm)</span>
                </div>
            </div>
            <div class="wifi-connect">→</div>
        `;
    }

    selectNetwork(network) {
        document.getElementById('ssid').value = network.ssid;
        document.getElementById('password').value = '';
        document.getElementById('password').focus();
    }

    async handleSubmit(e) {
        e.preventDefault();
        
        const formData = new FormData(this.wifiForm);
        const credentials = {
            ssid: formData.get('ssid'),
            password: formData.get('password')
        };

        if (!credentials.ssid) {
            this.showMessage('Please enter SSID', 'error');
            return;
        }

        this.setLoading(true);

        try {
            const response = await fetch('/configure', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                },
                body: JSON.stringify(credentials)
            });

            const result = await response.json();
            
            if (result.success) {
                this.showMessage('WiFi configured successfully! Device will restart and connect...', 'success');
                setTimeout(() => {
                    window.location.reload();
                }, 3000);
            } else {
                this.showMessage(`Configuration failed: ${result.message}`, 'error');
            }
        } catch (error) {
            console.error('Configuration failed:', error);
            this.showMessage('Configuration failed. Please try again.', 'error');
        } finally {
            this.setLoading(false);
        }
    }

    getSignalStrengthClass(rssi) {
        if (rssi >= -50) return 'signal-excellent';
        if (rssi >= -60) return 'signal-good';
        return 'signal-weak';
    }

    getSignalStrengthText(rssi) {
        if (rssi >= -50) return 'Excellent';
        if (rssi >= -60) return 'Good';
        if (rssi >= -70) return 'Fair';
        return 'Weak';
    }

    escapeHTML(str) {
        const div = document.createElement('div');
        div.textContent = str;
        return div.innerHTML;
    }

    setLoading(loading) {
        this.scanBtn.disabled = loading;
        this.scanBtn.textContent = loading ? 'Scanning...' : 'Scan Networks';
        
        if (loading) {
            document.body.classList.add('loading');
        } else {
            document.body.classList.remove('loading');
        }
    }

    showMessage(text, type) {
        this.message.textContent = text;
        this.message.className = `message ${type}`;
        this.message.classList.remove('hidden');
        
        setTimeout(() => {
            this.message.classList.add('hidden');
        }, 5000);
    }
}

// Initialize when DOM is loaded
document.addEventListener('DOMContentLoaded', () => {
    new WiFiConfig();
});