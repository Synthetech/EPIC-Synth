/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Vector Visualizers (ADSR Envelopes & Filter Curves)
 * ============================================================================
 */

class VisualizerManager {
    constructor() {
        this.ampVals = { a: 20, d: 40, s: 80, r: 30 };
        this.fltVals = { a: 10, d: 50, s: 64, r: 40 };
        this.tremVals = { a: 10, s: 127, r: 30 };
        this.vibrVals = { a: 10, s: 127, r: 30 };
        this.vcfVals = { a: 10, s: 127, r: 30 };
        this.pitchVals = { a: 0, d: 30, s: 0, depth: 0 };
        this.tremInvert = false;
        this.vibrInvert = false;
        this.vcfInvert = false;
        this.filterParams = { cutoff: 74, reso: 30, type: 1 }; // 0: OFF, 1: LP, 2: HP, 3: LPLT, 4: HPLT
        this.filter2Params = { cutoff: 127, reso: 0, type: 0 }; // 0: OFF, 1: LP, 2: HP, 3: BP, 4: Notch
        this.fltLink = false;
    }

    init() {
        this.drawEnvelope('amp');
        this.drawEnvelope('flt');
        this.drawASREnvelope('trem');
        this.drawASREnvelope('vibr');
        this.drawASREnvelope('vcf');
        this.drawPitchEG();
        this.drawFilterResponse();
        this.setupInteractions();
    }

    updateAmpADSR(key, val) {
        this.ampVals[key] = val;
        this.drawEnvelope('amp');
    }

    updateFltADSR(key, val) {
        this.fltVals[key] = val;
        this.drawEnvelope('flt');
    }

    updateTremASR(key, val) {
        this.tremVals[key] = val;
        this.drawASREnvelope('trem');
    }

    updateVibrASR(key, val) {
        this.vibrVals[key] = val;
        this.drawASREnvelope('vibr');
    }

    updateVcfASR(key, val) {
        this.vcfVals[key] = val;
        this.drawASREnvelope('vcf');
    }

    setInvert(type, isInverted) {
        if (type === 'trem') this.tremInvert = isInverted;
        if (type === 'vibr') this.vibrInvert = isInverted;
        if (type === 'vcf') this.vcfInvert = isInverted;
        this.drawASREnvelope(type);
    }

    updateFilter(key, val) {
        this.filterParams[key] = val;
        this.drawFilterResponse();
    }

    updateFilter2(key, val) {
        this.filter2Params[key] = val;
        this.drawFilterResponse();
    }

    updateFilterLink(isLinked) {
        this.fltLink = !!isLinked;
        this.drawFilterResponse();
    }

    updatePitchEG(key, val) {
        this.pitchVals[key] = val;
        this.drawPitchEG();
    }

    /**
     * Draw ASR vector curve for Tremolo and Vibrato
     * Sustain stays at its true depth/speed height (0 at bottom, 127 at top).
     * Normal: starts at bottom, climbs to Sustain, holds at Sustain, drops to bottom.
     * Inverted: starts at top, decreases to Sustain, holds at Sustain, climbs to top.
     */
    drawASREnvelope(type) {
        const svg = document.getElementById(`${type}-asr-svg`);
        const path = document.getElementById(`${type}-asr-path`);
        if (!svg || !path) return;

        const vals = type === 'trem' ? this.tremVals : (type === 'vcf' ? this.vcfVals : this.vibrVals);
        const isInverted = type === 'trem' ? this.tremInvert : (type === 'vcf' ? this.vcfInvert : this.vibrInvert);

        const width = 240;
        const height = 80;
        const bottomY = 70;
        const peakY = 12;

        const aW = Math.max(4, (vals.a / 127) * 75);
        const sW = 70;
        const rW = Math.max(4, (vals.r / 127) * 75);

        // Sustain level is un-flipped: 0 is always at bottomY, 127 is always at peakY
        const sY = bottomY - (vals.s / 127) * (bottomY - peakY);

        let p0, pA, pS, pR, d;

        if (!isInverted) {
            // Not inverted: starts at bottom, climbs to sustain level, holds at sustain, drops to bottom
            p0 = { x: 10, y: bottomY };
            pA = { x: p0.x + aW, y: sY };
            pS = { x: pA.x + sW, y: sY };
            pR = { x: pS.x + rW, y: bottomY };

            d = `
                M ${p0.x} ${p0.y}
                Q ${p0.x + aW * 0.4} ${p0.y * 0.5 + sY * 0.5} ${pA.x} ${pA.y}
                L ${pS.x} ${pS.y}
                Q ${pS.x + rW * 0.4} ${bottomY - (bottomY - sY) * 0.3} ${pR.x} ${pR.y}
                L ${pR.x} ${height}
                L ${p0.x} ${height}
                Z
            `;
        } else {
            // Inverted: starts at top (max depth/speed), decreases down to sustain level, holds at sustain, climbs back to top
            p0 = { x: 10, y: peakY };
            pA = { x: p0.x + aW, y: sY };
            pS = { x: pA.x + sW, y: sY };
            pR = { x: pS.x + rW, y: peakY };

            d = `
                M ${p0.x} ${p0.y}
                Q ${p0.x + aW * 0.4} ${peakY + (sY - peakY) * 0.5} ${pA.x} ${pA.y}
                L ${pS.x} ${pS.y}
                Q ${pS.x + rW * 0.4} ${peakY + (sY - peakY) * 0.5} ${pR.x} ${pR.y}
                L ${pR.x} ${peakY}
                L ${p0.x} ${peakY}
                Z
            `;
        }

        path.setAttribute('d', d);

        this.updateNode(`${type}-node-a`, pA.x, pA.y);
        this.updateNode(`${type}-node-s`, pS.x, pS.y);
        this.updateNode(`${type}-node-r`, pR.x, pR.y);
    }

    /**
     * Draw ADSR vector curve with exponential attack/decay slopes
     */
    drawEnvelope(type) {
        const svg = document.getElementById(`${type}-env-svg`);
        const path = document.getElementById(`${type}-env-path`);
        if (!svg || !path) return;

        const vals = type === 'amp' ? this.ampVals : this.fltVals;

        const width = 300;
        const height = 100;
        const bottomY = 90;
        const peakY = 15;

        // Map 0-127 values to coordinates
        // Total width allocation: Attack (up to 70px), Decay (up to 70px), Sustain (60px), Release (up to 80px)
        const aW = Math.max(5, (vals.a / 127) * 75);
        const dW = Math.max(5, (vals.d / 127) * 75);
        const sW = 60;
        const rW = Math.max(5, (vals.r / 127) * 80);

        // Sustain level (0 to 127 -> bottomY to peakY)
        const sY = bottomY - (vals.s / 127) * (bottomY - peakY);

        const p0 = { x: 5, y: bottomY };
        const pA = { x: p0.x + aW, y: peakY };
        const pD = { x: pA.x + dW, y: sY };
        const pS = { x: pD.x + sW, y: sY };
        const pR = { x: pS.x + rW, y: bottomY };

        // Exponential curve simulation using quadratic beziers
        const d = `
            M ${p0.x} ${p0.y}
            Q ${p0.x + aW * 0.3} ${p0.y * 0.5} ${pA.x} ${pA.y}
            Q ${pA.x + dW * 0.4} ${pD.y + (pA.y - pD.y) * 0.2} ${pD.x} ${pD.y}
            L ${pS.x} ${pS.y}
            Q ${pS.x + rW * 0.3} ${bottomY - (bottomY - sY) * 0.2} ${pR.x} ${pR.y}
            L ${pR.x} ${height}
            L ${p0.x} ${height}
            Z
        `;

        path.setAttribute('d', d);

        // Update glowing node circles
        this.updateNode(`${type}-node-a`, pA.x, pA.y);
        this.updateNode(`${type}-node-d`, pD.x, pD.y);
        this.updateNode(`${type}-node-s`, pS.x, pS.y);
        this.updateNode(`${type}-node-r`, pR.x, pR.y);
    }

    updateNode(id, x, y) {
        const node = document.getElementById(id);
        if (node) {
            node.setAttribute('cx', x);
            node.setAttribute('cy', y);
        }
    }

    /**
     * Build SVG path and peak marker coordinates for Filter 1 or Filter 2
     */
    buildFilterCurveData(params, isFilter2) {
        const height = 100;
        const baseline = 75;
        const filterType = params.type !== undefined ? params.type : (isFilter2 ? 0 : 1);

        let effectiveCutoff = params.cutoff;
        if (isFilter2 && this.fltLink) {
            effectiveCutoff = Math.max(0, Math.min(127, this.filterParams.cutoff + (params.cutoff - 64)));
        }

        const cutoffNorm = effectiveCutoff / 127;
        const resoNorm = params.reso / 127;
        const cx = 30 + cutoffNorm * 220;
        const cy = baseline - resoNorm * 45;
        let nodeY = cy;
        let d = '';

        if (filterType === 0) {
            // OFF: flat line across baseline
            d = `
                M 10 ${baseline}
                L 290 ${baseline}
                L 290 ${height}
                L 10 ${height}
                Z
            `;
        } else if (filterType === 1 || (!isFilter2 && filterType === 3)) {
            // Low Pass / LowPassLT
            d = `
                M 10 ${baseline}
                L ${Math.max(10, cx - 40)} ${baseline}
                Q ${cx - 10} ${cy} ${cx} ${cy}
                Q ${cx + 25} ${baseline + 15} ${Math.min(290, cx + 80)} ${height}
                L 290 ${height}
                L 10 ${height}
                Z
            `;
        } else if (filterType === 2 || (!isFilter2 && filterType === 4)) {
            // High Pass / HighPassLT
            d = `
                M 10 ${height}
                L ${Math.max(10, cx - 80)} ${height}
                Q ${cx - 25} ${baseline + 15} ${cx} ${cy}
                Q ${cx + 10} ${cy} ${Math.min(290, cx + 40)} ${baseline}
                L 290 ${baseline}
                L 290 ${height}
                Z
            `;
        } else if (isFilter2 && filterType === 3) {
            // Band Pass: attenuates below and above center cutoff
            const span = 85 - resoNorm * 40;
            const leftFoot = Math.max(10, cx - span);
            const rightFoot = Math.min(290, cx + span);
            d = `
                M 10 ${height}
                L ${leftFoot} ${height}
                Q ${cx - span * 0.25} ${baseline + 10} ${cx} ${cy}
                Q ${cx + span * 0.25} ${baseline + 10} ${rightFoot} ${height}
                L 290 ${height}
                L 10 ${height}
                Z
            `;
        } else if (isFilter2 && filterType === 4) {
            // Notch: passes lows and highs, notches at center cutoff
            const span = 65 - resoNorm * 35;
            const leftEdge = Math.max(10, cx - span);
            const rightEdge = Math.min(290, cx + span);
            const dipY = 97;
            nodeY = 90 - resoNorm * 12;
            d = `
                M 10 ${baseline}
                L ${leftEdge} ${baseline}
                Q ${cx - span * 0.3} ${baseline} ${cx} ${dipY}
                Q ${cx + span * 0.3} ${baseline} ${rightEdge} ${baseline}
                L 290 ${baseline}
                L 290 ${height}
                L 10 ${height}
                Z
            `;
        }

        return { filterType, cx, cy: nodeY, d };
    }

    /**
     * Draw Resonant Filter frequency response curves (Filter 1 + transparent Filter 2 overlay)
     */
    drawFilterResponse() {
        const layers = [
            { pathId: 'filter-curve-path', nodeId: 'filter-peak-node', params: this.filterParams, isFilter2: false },
            { pathId: 'filter2-curve-path', nodeId: 'filter2-peak-node', params: this.filter2Params, isFilter2: true }
        ];

        layers.forEach(({ pathId, nodeId, params, isFilter2 }) => {
            const path = document.getElementById(pathId);
            const node = document.getElementById(nodeId);
            if (!path) return;

            const { filterType, cx, cy, d } = this.buildFilterCurveData(params, isFilter2);
            if (isFilter2 && filterType === 0) {
                path.style.display = 'none';
                if (node) node.style.display = 'none';
                return;
            }

            path.style.display = '';
            path.setAttribute('d', d);

            if (node) {
                if (filterType === 0) {
                    node.style.display = 'none';
                } else {
                    node.style.display = '';
                    node.setAttribute('cx', cx);
                    node.setAttribute('cy', cy);
                }
            }
        });
    }

    /**
     * Draw Pitch EG curve (Attack, Decay, Sustain tail)
     * Positive Depth: starts at bottom (y=70), peaks at top (y=12), drops to sustain level.
     * Sustain=0 is at bottom (y=70), Sustain=127 is at top (y=12).
     * Negative Depth: flipped vertically, starts at top (y=12), dips to peak at bottom (y=70).
     * Sustain=0 is at top (y=12), Sustain=127 is at bottom (y=70).
     * Depth=0: flat center line with grab nodes hidden.
     */
    drawPitchEG() {
        const svg = document.getElementById('pitch-eg-svg');
        const path = document.getElementById('pitch-eg-path');
        if (!svg || !path) return;

        const nodeA = document.getElementById('pitch-node-a');
        const nodeD = document.getElementById('pitch-node-d');
        const nodeS = document.getElementById('pitch-node-s');

        const vals = this.pitchVals;
        const depth = vals.depth; // -63 .. +63

        if (depth === 0) {
            path.setAttribute('d', 'M 8 70 L 182 70');
            if (nodeA) nodeA.style.display = 'none';
            if (nodeD) nodeD.style.display = 'none';
            if (nodeS) nodeS.style.display = 'none';
            return;
        }

        if (nodeA) nodeA.style.display = '';
        if (nodeD) nodeD.style.display = '';
        if (nodeS) nodeS.style.display = '';

        const aW = Math.max(4, (vals.a / 127) * 70);
        const dW = Math.max(4, (vals.d / 127) * 75);
        const sNorm = vals.s / 127;
        const sTail = 28;

        let p0, pA, pD, pS, d;

        if (depth > 0) {
            // Positive Depth: starts at bottom (y=70), ATK node moves UPWARDS toward y=12 as depth increases
            const normDepth = depth / 63;
            const peakY = 70 - normDepth * 58;
            // Sustain: when Sustain=0, sY=70 (bottom, even with where ATK starts); when Sustain=127, sY reaches peakY
            const sY = 70 - sNorm * (70 - peakY);

            p0 = { x: 8, y: 70 };
            pA = { x: 8 + aW, y: peakY };
            pD = { x: 8 + aW + dW, y: sY };
            pS = { x: 8 + aW + dW + sTail, y: sY };

            d = `
                M ${p0.x} ${p0.y}
                Q ${p0.x + aW * 0.3} ${70 - (70 - peakY) * 0.5} ${pA.x} ${pA.y}
                Q ${pA.x + dW * 0.4} ${pD.y + (pA.y - pD.y) * 0.2} ${pD.x} ${pD.y}
                L ${pS.x} ${pS.y}
                L ${pS.x} 70
                L ${p0.x} 70
                Z
            `;
        } else {
            // Negative Depth: flipped vertically, starts at top (y=12), ATK node moves DOWNWARDS toward y=70 as negative depth increases
            const absNormDepth = Math.abs(depth) / 63;
            const peakY = 12 + absNormDepth * 58;
            // Sustain: when Sustain=0, sY=12 (top, even with where ATK starts); when Sustain=127, sY reaches peakY (bottom)
            const sY = 12 + sNorm * (peakY - 12);

            p0 = { x: 8, y: 12 };
            pA = { x: 8 + aW, y: peakY };
            pD = { x: 8 + aW + dW, y: sY };
            pS = { x: 8 + aW + dW + sTail, y: sY };

            d = `
                M ${p0.x} ${p0.y}
                Q ${p0.x + aW * 0.3} ${12 + (peakY - 12) * 0.5} ${pA.x} ${pA.y}
                Q ${pA.x + dW * 0.4} ${pD.y + (pA.y - pD.y) * 0.2} ${pD.x} ${pD.y}
                L ${pS.x} ${pS.y}
                L ${pS.x} 12
                L ${p0.x} 12
                Z
            `;
        }

        path.setAttribute('d', d);
        this.updateNode('pitch-node-a', pA.x, pA.y);
        this.updateNode('pitch-node-d', pD.x, pD.y);
        this.updateNode('pitch-node-s', pS.x, pS.y);
    }

    /**
     * ========================================================================
     * Interactive Click & Drag Handling for Graph Nodes
     * ========================================================================
     */
    setupInteractions() {
        this.setupADSRInteractions('amp', { a: 41, d: 42, s: 43, r: 44 });
        this.setupADSRInteractions('flt', { a: 45, d: 46, s: 47, r: 48 });
        this.setupFilterResponseInteractions();
        this.setupASRInteractions('trem', { a: 82, s: 83, r: 84 });
        this.setupASRInteractions('vcf', { a: 115, s: 116, r: 117 });
        this.setupASRInteractions('vibr', { a: 2, s: 3, r: 4 });
        this.setupPitchEGInteractions();
    }

    getSVGPoint(svg, e) {
        if (!svg) return { x: 0, y: 0 };
        const pt = svg.createSVGPoint();
        pt.x = e.clientX;
        pt.y = e.clientY;
        const ctm = svg.getScreenCTM();
        if (!ctm) return { x: 0, y: 0 };
        return pt.matrixTransform(ctm.inverse());
    }

    attachNodeDrag(node, onDrag) {
        if (!node) return;
        let isDragging = false;

        node.addEventListener('pointerdown', (e) => {
            isDragging = true;
            try { node.setPointerCapture(e.pointerId); } catch (_) {}
            node.classList.add('dragging');
            e.preventDefault();
            e.stopPropagation();
        });

        node.addEventListener('pointermove', (e) => {
            if (!isDragging) return;
            onDrag(e);
        });

        const stopDrag = (e) => {
            if (isDragging) {
                isDragging = false;
                node.classList.remove('dragging');
                try { node.releasePointerCapture(e.pointerId); } catch (_) {}
            }
        };

        node.addEventListener('pointerup', stopDrag);
        node.addEventListener('pointercancel', stopDrag);
    }

    sendParam(cc, val) {
        val = Math.max(0, Math.min(127, Math.round(val)));
        if (window.ccToKnobs && window.ccToKnobs.has(cc)) {
            window.ccToKnobs.get(cc).forEach(k => {
                k.setValue(val, true);
            });
        } else if (window.synthMidi) {
            window.synthMidi.sendCC(cc, val);
        }
    }

    setupADSRInteractions(type, ccs) {
        const svg = document.getElementById(`${type}-env-svg`);
        if (!svg) return;

        const nodeA = document.getElementById(`${type}-node-a`);
        const nodeD = document.getElementById(`${type}-node-d`);
        const nodeS = document.getElementById(`${type}-node-s`);
        const nodeR = document.getElementById(`${type}-node-r`);

        // Attack: drag horizontal adjusts Attack Time
        this.attachNodeDrag(nodeA, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const aW = pt.x - 5;
            const a = (aW / 75) * 127;
            this.sendParam(ccs.a, a);
        });

        // Decay: drag horizontal adjusts Decay Time, drag vertical adjusts Sustain Level
        this.attachNodeDrag(nodeD, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const vals = type === 'amp' ? this.ampVals : this.fltVals;
            const aW = Math.max(5, (vals.a / 127) * 75);
            const dW = pt.x - (5 + aW);
            const d = (dW / 75) * 127;
            const s = ((90 - pt.y) / 75) * 127;
            this.sendParam(ccs.d, d);
            this.sendParam(ccs.s, s);
        });

        // Sustain: drag vertical adjusts Sustain Level
        this.attachNodeDrag(nodeS, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const s = ((90 - pt.y) / 75) * 127;
            this.sendParam(ccs.s, s);
        });

        // Release: drag horizontal adjusts Release Time
        this.attachNodeDrag(nodeR, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const vals = type === 'amp' ? this.ampVals : this.fltVals;
            const aW = Math.max(5, (vals.a / 127) * 75);
            const dW = Math.max(5, (vals.d / 127) * 75);
            const sStart = 5 + aW + dW + 60;
            const rW = pt.x - sStart;
            const r = (rW / 80) * 127;
            this.sendParam(ccs.r, r);
        });
    }

    setupASRInteractions(type, ccs) {
        const svg = document.getElementById(`${type}-asr-svg`);
        if (!svg) return;

        const nodeA = document.getElementById(`${type}-node-a`);
        const nodeS = document.getElementById(`${type}-node-s`);
        const nodeR = document.getElementById(`${type}-node-r`);

        // Attack: drag horizontal adjusts Attack Time, vertical adjusts Sustain Level
        this.attachNodeDrag(nodeA, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const aW = pt.x - 10;
            const a = (aW / 75) * 127;
            const s = ((70 - pt.y) / 58) * 127;
            this.sendParam(ccs.a, a);
            this.sendParam(ccs.s, s);
        });

        // Sustain: drag vertical adjusts Sustain Level
        this.attachNodeDrag(nodeS, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const s = ((70 - pt.y) / 58) * 127;
            this.sendParam(ccs.s, s);
        });

        // Release: drag horizontal adjusts Release Time
        this.attachNodeDrag(nodeR, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const vals = type === 'trem' ? this.tremVals : (type === 'vcf' ? this.vcfVals : this.vibrVals);
            const aW = Math.max(4, (vals.a / 127) * 75);
            const sStart = 10 + aW + 70;
            const rW = pt.x - sStart;
            const r = (rW / 75) * 127;
            this.sendParam(ccs.r, r);
        });
    }

    setupFilterResponseInteractions() {
        const svg = document.getElementById('filter-response-svg');
        const node1 = document.getElementById('filter-peak-node');
        const node2 = document.getElementById('filter2-peak-node');
        if (!svg) return;

        // Filter 1 Peak node: horizontal adjusts Cutoff (CC 74), vertical adjusts Resonance (CC 71)
        if (node1) {
            this.attachNodeDrag(node1, (e) => {
                const pt = this.getSVGPoint(svg, e);
                const cutoff = ((pt.x - 30) / 220) * 127;
                const reso = ((75 - pt.y) / 45) * 127;
                this.sendParam(74, cutoff);
                this.sendParam(71, reso);
            });
        }

        // Filter 2 Peak node: horizontal adjusts Cutoff 2 (CC 75, or offset when linked), vertical adjusts Reso 2 (CC 76)
        if (node2) {
            this.attachNodeDrag(node2, (e) => {
                const pt = this.getSVGPoint(svg, e);
                const effCutoff = Math.max(0, Math.min(127, ((pt.x - 30) / 220) * 127));
                const cutoff2 = this.fltLink
                    ? effCutoff - this.filterParams.cutoff + 64
                    : effCutoff;
                const reso2 = this.filter2Params.type === 4
                    ? ((90 - pt.y) / 12) * 127
                    : ((75 - pt.y) / 45) * 127;
                this.sendParam(75, cutoff2);
                this.sendParam(76, reso2);
            });
        }
    }

    setupPitchEGInteractions() {
        const svg = document.getElementById('pitch-eg-svg');
        if (!svg) return;

        const nodeA = document.getElementById('pitch-node-a');
        const nodeD = document.getElementById('pitch-node-d');
        const nodeS = document.getElementById('pitch-node-s');

        // Attack: drag horizontal adjusts Attack Time (CC 31), vertical adjusts Pitch Depth (CC 30)
        this.attachNodeDrag(nodeA, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const aW = pt.x - 8;
            const a = (aW / 70) * 127;
            this.sendParam(31, a);

            const currDepth = this.pitchVals.depth;
            if (currDepth >= 0) {
                // Positive depth (normal view): pt.y from 70 (0 depth) up to 12 (+63 depth)
                // Cannot reach 0: clamp min to 1 so only Pitch Depth knob can reach 0
                const norm = (70 - pt.y) / 58;
                const depth = Math.max(1, Math.min(63, Math.round(norm * 63)));
                this.sendParam(30, depth + 63);
            } else {
                // Negative depth (flip mode): pt.y from 12 (0 depth) down to 70 (-63 depth)
                // Cannot reach 0: clamp max to -1 so only Pitch Depth knob can reach 0
                const norm = (pt.y - 12) / 58;
                const depth = Math.min(-1, Math.max(-63, Math.round(-norm * 63)));
                this.sendParam(30, depth + 63);
            }
        });

        // Decay: drag horizontal adjusts Decay Time (CC 32), vertical adjusts Sustain Level (CC 33)
        this.attachNodeDrag(nodeD, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const aW = Math.max(4, (this.pitchVals.a / 127) * 70);
            const dW = pt.x - (8 + aW);
            const d = (dW / 75) * 127;
            this.sendParam(32, d);

            const depth = this.pitchVals.depth;
            if (depth > 0.5) {
                const peakY = 70 - (depth / 63) * 58;
                const sRange = 70 - peakY;
                if (sRange > 1) {
                    const s = ((70 - pt.y) / sRange) * 127;
                    this.sendParam(33, s);
                }
            } else if (depth < -0.5) {
                const peakY = 12 + (Math.abs(depth) / 63) * 58;
                const sRange = peakY - 12;
                if (sRange > 1) {
                    const s = ((pt.y - 12) / sRange) * 127;
                    this.sendParam(33, s);
                }
            }
        });

        // Sustain: drag vertical adjusts Sustain Level (CC 33)
        this.attachNodeDrag(nodeS, (e) => {
            const pt = this.getSVGPoint(svg, e);
            const depth = this.pitchVals.depth;
            if (depth > 0.5) {
                const peakY = 70 - (depth / 63) * 58;
                const sRange = 70 - peakY;
                if (sRange > 1) {
                    const s = ((70 - pt.y) / sRange) * 127;
                    this.sendParam(33, s);
                }
            } else if (depth < -0.5) {
                const peakY = 12 + (Math.abs(depth) / 63) * 58;
                const sRange = peakY - 12;
                if (sRange > 1) {
                    const s = ((pt.y - 12) / sRange) * 127;
                    this.sendParam(33, s);
                }
            }
        });
    }
}

window.visualizers = new VisualizerManager();
