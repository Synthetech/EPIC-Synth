/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - High-Performance Rotary Knob Component
 * ============================================================================
 */

class RotaryKnob {
    constructor(container, options = {}) {
        this.container = container;
        this.cc = parseInt(container.dataset.cc, 10);
        this.min = options.min !== undefined ? options.min : (parseInt(container.dataset.min, 10) || 0);
        this.max = options.max !== undefined ? options.max : (parseInt(container.dataset.max, 10) || 127);
        this.defaultVal = options.defaultVal !== undefined ? options.defaultVal : (parseInt(container.dataset.default, 10) || 64);
        this.value = options.value !== undefined ? options.value : (parseInt(container.dataset.val, 10) || this.defaultVal);
        this.unit = container.dataset.unit || '';
        this.displayFn = options.displayFn || null;
        this.onChange = options.onChange || null;

        this.startAngle = -135; // 7 o'clock
        this.endAngle = 135;    // 5 o'clock
        this.totalAngle = 270;

        this.initDOM();
        this.attachEvents();
        this.container._rotaryKnob = this;
        this.setValue(this.value, false);
    }

    initDOM() {
        const isCompact = this.container.classList.contains('compact');
        const size = isCompact ? 38 : 52;
        const radius = isCompact ? 15 : 22;
        const strokeWidth = isCompact ? 3 : 4;
        const circumference = 2 * Math.PI * radius;
        this.size = size;
        this.circumference = circumference;
        this.isBipolar = !!this.container.dataset.bipolar;

        const disc = document.createElement('div');
        disc.className = 'knob-disc';

        disc.innerHTML = `
            <svg class="knob-ring" viewBox="0 0 ${size} ${size}">
                <circle class="knob-ring-bg" cx="${size/2}" cy="${size/2}" r="${radius}"
                    stroke-dasharray="${circumference * (this.totalAngle / 360)} ${circumference}"
                    stroke-dashoffset="0"
                    transform="rotate(${this.startAngle} ${size/2} ${size/2})"></circle>
                <circle class="knob-ring-val" cx="${size/2}" cy="${size/2}" r="${radius}"
                    stroke-dasharray="${circumference}"
                    stroke-dashoffset="${circumference}"
                    transform="rotate(${this.startAngle} ${size/2} ${size/2})"></circle>
            </svg>
            <div class="knob-pointer"></div>
        `;

        this.disc = disc;
        this.ringVal = disc.querySelector('.knob-ring-val');
        this.pointer = disc.querySelector('.knob-pointer');

        // Label
        const labelText = this.container.dataset.label || 'KNOB';
        const label = document.createElement('span');
        label.className = 'knob-label';
        label.textContent = labelText;

        // Value readout badge
        const badge = document.createElement('span');
        badge.className = 'knob-val-badge';
        badge.textContent = this.formatDisplay(this.value);
        this.badge = badge;

        this.container.appendChild(disc);
        this.container.appendChild(label);
        this.container.appendChild(badge);
    }

    formatDisplay(val) {
        if (this.displayFn) return this.displayFn(val);
        if (this.container.dataset.oscs) {
            const count = val <= 42 ? 3 : (val <= 85 ? 4 : 5);
            return `${count} OSC`;
        }
        if (this.container.dataset.bend) {
            return `+${val} SEMITONES`;
        }
        if (this.container.dataset.bpm) {
            const bpm = Math.round(40 + ((val * 200) / 127));
            return `${bpm}`;
        }
        if (this.container.dataset.semitone) {
            const st = Math.max(-24, Math.min(24, Math.round((val * 48) / 127) - 24));
            return (st > 0 ? `+${st}` : `${st}`);
        }
        if (this.container.dataset.bipolar) {
            const center = (this.defaultVal === 64) ? 64 : 63;
            const bi = Math.round(val - center);
            return (bi > 0 ? `+${bi}` : `${bi}`);
        }
        return `${val}${this.unit}`;
    }

    setValue(newVal, notify = true) {
        if (this.container.dataset.oscs) {
            const count = newVal <= 42 ? 3 : (newVal <= 85 ? 4 : 5);
            this.value = (count === 3) ? 0 : ((count === 4) ? 64 : 127);
        } else if (this.container.dataset.semitone) {
            const st = Math.max(-24, Math.min(24, Math.round((newVal * 48) / 127) - 24));
            this.value = Math.max(0, Math.min(127, Math.round(((st + 24) * 127) / 48)));
        } else {
            this.value = Math.max(this.min, Math.min(this.max, Math.round(newVal)));
        }
        
        // Normalize 0.0 to 1.0
        const norm = (this.value - this.min) / (this.max - this.min || 1);
        
        // Update needle rotation
        const angle = this.startAngle + norm * this.totalAngle;
        this.pointer.style.transform = `rotate(${angle}deg)`;

        // Update SVG arc light trace
        const center = this.size / 2;
        if (this.isBipolar) {
            let biNorm = 0;
            if (this.value > 63) {
                biNorm = (this.value - 63) / (this.max - 63 || 63);
            } else if (this.value < 63) {
                biNorm = (this.value - 63) / (63 - this.min || 63);
            }
            biNorm = Math.max(-1, Math.min(1, biNorm));

            const halfAngle = this.totalAngle / 2; // 135 deg
            const arcDegrees = Math.abs(biNorm) * halfAngle;
            const arcLength = (arcDegrees / 360) * this.circumference;

            if (arcDegrees < 0.5) {
                // Completely clear when at 0 (no dot or cap)
                this.ringVal.style.opacity = '0';
                this.ringVal.style.strokeDasharray = `0 ${this.circumference}`;
            } else {
                this.ringVal.style.opacity = '1';
                if (biNorm >= 0) {
                    // Full right from 0 (clockwise from 12 o'clock)
                    this.ringVal.setAttribute('transform', `rotate(0 ${center} ${center})`);
                } else {
                    // Full left from 0 (counter-clockwise from 12 o'clock)
                    this.ringVal.setAttribute('transform', `rotate(${-arcDegrees} ${center} ${center})`);
                }
                this.ringVal.style.strokeDasharray = `${arcLength.toFixed(1)} ${this.circumference.toFixed(1)}`;
                this.ringVal.style.strokeDashoffset = '0';
            }
        } else {
            const activeArc = norm * (this.totalAngle / 360) * this.circumference;
            if (norm <= 0.005) {
                // When knob is at 0, no light
                this.ringVal.style.opacity = '0';
                this.ringVal.style.strokeDasharray = `0 ${this.circumference.toFixed(1)}`;
            } else {
                this.ringVal.style.opacity = '1';
                this.ringVal.setAttribute('transform', `rotate(${this.startAngle} ${center} ${center})`);
                this.ringVal.style.strokeDasharray = `${activeArc.toFixed(1)} ${this.circumference.toFixed(1)}`;
                this.ringVal.style.strokeDashoffset = '0';
            }
        }

        // Update badge text
        this.badge.textContent = this.formatDisplay(this.value);

        if (notify && this.onChange) {
            this.onChange(this.value, this.cc);
        }
    }

    attachEvents() {
        let isDragging = false;
        let startY = 0;
        let startVal = 0;
        let lastClickTime = 0;

        const resetToZeroOrDefault = () => {
            // For Pan Center, 64 is dead center. For Pitch Depth or other bipolar knobs, 63 represents 0. For others, defaultVal.
            const resetVal = (this.container.id === 'pan-center-knob') ? 64 : ((this.isBipolar || this.container.id === 'pitch-depth-knob') ? 63 : this.defaultVal);
            this.setValue(resetVal, true);
        };

        const onPointerDown = (e) => {
            const now = Date.now();
            if (now - lastClickTime < 350) {
                // Double-click / double-tap detected
                isDragging = false;
                lastClickTime = 0;
                resetToZeroOrDefault();
                e.preventDefault();
                return;
            }
            lastClickTime = now;

            isDragging = true;
            startY = e.clientY || (e.touches && e.touches[0].clientY);
            startVal = this.value;
            window.addEventListener('pointermove', onPointerMove);
            window.addEventListener('pointerup', onPointerUp);
            e.preventDefault();
        };

        const onPointerMove = (e) => {
            if (!isDragging) return;
            const currentY = e.clientY || (e.touches && e.touches[0].clientY);
            const deltaY = startY - currentY;
            
            // Hold Shift for ultra-fine precision
            const sensitivity = e.shiftKey ? 0.2 : 0.75;
            const range = this.max - this.min;
            const step = (deltaY * sensitivity * (range / 128));
            
            this.setValue(startVal + step, true);
        };

        const onPointerUp = () => {
            if (isDragging) {
                isDragging = false;
                window.removeEventListener('pointermove', onPointerMove);
                window.removeEventListener('pointerup', onPointerUp);
            }
        };

        this.disc.addEventListener('pointerdown', onPointerDown);

        // Double-click resets to zero (or default)
        this.container.addEventListener('dblclick', (e) => {
            e.preventDefault();
            resetToZeroOrDefault();
        });

        // Mouse wheel adjustment: 1 step per tick (1 semitone per tick for semitone controls)
        this.disc.addEventListener('wheel', (e) => {
            e.preventDefault();
            if (this.container.dataset.semitone) {
                const curSt = Math.max(-24, Math.min(24, Math.round((this.value * 48) / 127) - 24));
                const nextSt = Math.max(-24, Math.min(24, curSt + (e.deltaY < 0 ? 1 : -1)));
                const nextVal = Math.round(((nextSt + 24) * 127) / 48);
                this.setValue(nextVal, true);
            } else {
                const step = e.deltaY < 0 ? 1 : -1;
                this.setValue(this.value + step, true);
            }
        }, { passive: false });
    }
}

window.RotaryKnob = RotaryKnob;
