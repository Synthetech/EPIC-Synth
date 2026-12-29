/**
 * ============================================================================
 * AETHERIUS SYNTH PRO - Custom In-Page Glass Dropdown Component
 * Completely replaces native OS <select> popups with in-page glassmorphic UI.
 * Zero keyboard focus theft, zero key-repeat jitter, 100% uninterrupted play.
 * ============================================================================
 */

class GlassDropdownManager {
    constructor() {
        this.dropdowns = new Map();
        this.init();
    }

    init() {
        // Upgrade all existing select elements
        this.upgradeAll();

        // Close any open dropdowns when clicking outside
        document.addEventListener('pointerdown', (e) => {
            if (!e.target.closest('.glass-dropdown')) {
                this.closeAll();
            }
        });

        // Automatically upgrade any dynamically rendered selects (e.g. sequencer grid)
        const bodyObserver = new MutationObserver(() => {
            this.upgradeAll();
        });
        bodyObserver.observe(document.body, { childList: true, subtree: true });
    }

    closeAll() {
        document.querySelectorAll('.glass-dropdown.open').forEach(el => {
            el.classList.remove('open');
            const group = el.closest('.modwheel-group') || el.closest('.arp-select-group') || el.closest('.pan-mode-wrap') || el.closest('.pan-selectors-row');
            if (group) group.classList.remove('dropdown-open');
            const card = el.closest('.glass-panel') || el.closest('.utility-card');
            if (card) card.classList.remove('dropdown-open');
            if (el.parentElement && el.parentElement.dataset.prevZIndex !== undefined) {
                el.parentElement.style.zIndex = el.parentElement.dataset.prevZIndex;
                delete el.parentElement.dataset.prevZIndex;
            }
        });
        document.querySelectorAll('.dropdown-open').forEach(el => el.classList.remove('dropdown-open'));
    }

    upgradeAll() {
        const selects = document.querySelectorAll('select');
        selects.forEach(sel => this.upgradeSelect(sel));
    }

    upgradeSelect(selectEl) {
        if (!selectEl || selectEl.dataset.glassUpgraded === 'true') return;
        selectEl.dataset.glassUpgraded = 'true';

        // Hide native select visually while preserving its accessibility and event handling
        selectEl.style.display = 'none';

        // Create the wrapper
        const wrapper = document.createElement('div');
        wrapper.className = 'glass-dropdown';
        if (selectEl.id) wrapper.dataset.for = selectEl.id;

        // Create trigger button (tabindex -1 so it never steals laptop keyboard focus)
        const trigger = document.createElement('div');
        trigger.className = 'glass-dropdown-trigger';
        trigger.setAttribute('tabindex', '-1');

        const label = document.createElement('span');
        label.className = 'glass-dropdown-label';
        
        const chevron = document.createElement('span');
        chevron.className = 'glass-dropdown-chevron';
        chevron.innerHTML = '&#9662;'; // Down triangle

        trigger.appendChild(label);
        trigger.appendChild(chevron);

        // Create dropdown menu container
        const menu = document.createElement('div');
        menu.className = 'glass-dropdown-menu';

        wrapper.appendChild(trigger);
        wrapper.appendChild(menu);

        // Insert wrapper right after the native select
        selectEl.parentNode.insertBefore(wrapper, selectEl.nextSibling);

        // Helper to rebuild menu options from native select
        const rebuildItems = () => {
            menu.innerHTML = '';
            const options = Array.from(selectEl.options);
            
            const selectedOpt = selectEl.options[selectEl.selectedIndex] || options[0];
            label.textContent = selectedOpt ? selectedOpt.textContent : '';

            options.forEach(opt => {
                const item = document.createElement('div');
                item.className = 'glass-dropdown-item';
                if (opt.value === selectEl.value) {
                    item.classList.add('active');
                }
                if (opt.disabled) {
                    item.classList.add('disabled');
                }
                item.textContent = opt.textContent;
                item.dataset.value = opt.value;

                const selectOption = (e) => {
                    if (e) {
                        e.preventDefault();
                        e.stopPropagation();
                    }
                    if (opt.disabled) return;

                    selectEl.value = opt.value;
                    label.textContent = opt.textContent;

                    menu.querySelectorAll('.glass-dropdown-item').forEach(i => i.classList.remove('active'));
                    item.classList.add('active');

                    // Record interaction timestamp to prevent click bleed-through to underlying backdrops/modals
                    window._lastDropdownClickTime = Date.now();

                    // Close menu after a brief moment so the release action is captured by the item itself
                    setTimeout(() => {
                        wrapper.classList.remove('open');
                    }, 40);

                    // Dispatch native change event so all existing synth CC/SysEx listeners fire normally
                    selectEl.dispatchEvent(new Event('change', { bubbles: true }));
                };

                item.addEventListener('pointerdown', selectOption);
                item.addEventListener('pointerup', (e) => {
                    e.preventDefault();
                    e.stopPropagation();
                });
                item.addEventListener('click', (e) => {
                    e.preventDefault();
                    e.stopPropagation();
                });

                menu.appendChild(item);
            });
        };

        rebuildItems();

        // Toggle open/close on trigger click
        trigger.addEventListener('pointerdown', (e) => {
            e.preventDefault();
            e.stopPropagation();
            const isOpen = wrapper.classList.contains('open');
            this.closeAll();
            if (!isOpen) {
                wrapper.classList.add('open');
                const group = wrapper.closest('.modwheel-group') || wrapper.closest('.arp-select-group') || wrapper.closest('.pan-mode-wrap') || wrapper.closest('.pan-selectors-row');
                if (group) group.classList.add('dropdown-open');
                const card = wrapper.closest('.glass-panel') || wrapper.closest('.utility-card');
                if (card) card.classList.add('dropdown-open');
                if (wrapper.parentElement) {
                    wrapper.parentElement.dataset.prevZIndex = wrapper.parentElement.style.zIndex || '';
                    wrapper.parentElement.style.zIndex = '99999';
                }
            }
        });

        // Listen for programmatic value updates on native select
        selectEl.addEventListener('change', () => {
            const currentOpt = selectEl.options[selectEl.selectedIndex];
            if (currentOpt) {
                label.textContent = currentOpt.textContent;
                menu.querySelectorAll('.glass-dropdown-item').forEach(i => {
                    if (i.dataset.value === selectEl.value) {
                        i.classList.add('active');
                    } else {
                        i.classList.remove('active');
                    }
                });
            }
        });

        // Observe DOM mutations on <select> (e.g. MIDI ports dynamically scanned or options modified)
        const observer = new MutationObserver(() => {
            rebuildItems();
        });
        observer.observe(selectEl, { childList: true, subtree: true, attributes: true });

        this.dropdowns.set(selectEl, { wrapper, rebuild: rebuildItems });
    }

    syncSelect(selectEl) {
        if (!selectEl) return;
        const entry = this.dropdowns.get(selectEl);
        if (entry && entry.wrapper) {
            const label = entry.wrapper.querySelector('.glass-dropdown-label');
            const menu = entry.wrapper.querySelector('.glass-dropdown-menu');
            const currentOpt = selectEl.options[selectEl.selectedIndex];
            if (currentOpt && label) {
                label.textContent = currentOpt.textContent;
            }
            if (menu) {
                menu.querySelectorAll('.glass-dropdown-item').forEach(i => {
                    if (i.dataset.value === selectEl.value) {
                        i.classList.add('active');
                    } else {
                        i.classList.remove('active');
                    }
                });
            }
        }
    }

    refreshSelect(selectEl) {
        if (!selectEl) return;
        const entry = this.dropdowns.get(selectEl);
        if (entry && typeof entry.rebuild === 'function') {
            entry.rebuild();
        }
    }
}

// Instantiate on DOM ready
if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', () => {
        window.glassDropdowns = new GlassDropdownManager();
    });
} else {
    window.glassDropdowns = new GlassDropdownManager();
}
