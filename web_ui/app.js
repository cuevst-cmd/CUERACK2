import * as Juce from './juce/index.js';

/* ==========================================================================
   CUE RACK — Professional flat audio workspace
   Realtime animated metering and JUCE/APVTS control bridge
   ========================================================================== */

document.addEventListener('DOMContentLoaded', () => { try {

  // ---- 1. COLOR-CODING MATRIX FOR ALL MODULES -----------------------------
  const moduleColorMap = {
    'eq': { name: 'FADER EQ', color: '#c9824f', category: 'FREQ' },
    'comp': { name: 'BUS COMP', color: '#c69a68', category: 'DYN' },
    'limiter': { name: 'LIMITER', color: '#bf6d70', category: 'PEAK' },
    'delay': { name: 'TAPE DELAY', color: '#b29b69', category: 'TIME' },
    'amp': { name: 'GUITAR AMP', color: '#789582', category: 'TUBE' },
    'drive': { name: 'SATURATION', color: '#bd754f', category: 'DRIVE' },
    'reverb': { name: 'PLATE REVERB', color: '#718b9b', category: 'SPACE' },
    'imager': { name: 'STEREO IMAGER', color: '#82798f', category: 'WIDTH' },
    'crusher': { name: 'BITCRUSHER', color: '#9c737c', category: 'LO-FI' },
    'halftime': { name: 'HALFTIME', color: '#718197', category: 'SLOW' },
    'modulation': { name: 'MODULATION', color: '#817486', category: 'MOD' },
    'master': { name: 'MASTER', color: '#ff6900', category: 'MAIN' }
  };

  const gridContainer = document.getElementById('boardGrid');
  const registeredNativeSliders = window.__JUCE__?.initialisationData?.__juce__sliders;
  const hasNativeJuceBackend = Array.isArray(registeredNativeSliders)
    && registeredNativeSliders.includes('compThresh');
  const juceBackend = hasNativeJuceBackend ? window.__JUCE__.backend : null;
  const slotVisibility = { master: true };

  // Use JUCE's supported frontend module verbatim.  Hand-rolled relay
  // protocols are intentionally avoided: this object owns the exact event
  // names, scaling rules and initial-update handshake expected by JUCE 8.
  const compGainReductionState = hasNativeJuceBackend
    ? Juce.getSliderState('compGainReductionMeter')
    : null;
  const registeredNativeToggles = window.__JUCE__?.initialisationData?.__juce__toggles;
  const nativeCompPowerState = hasNativeJuceBackend
    && Array.isArray(registeredNativeToggles)
    && registeredNativeToggles.includes('compPower')
      ? Juce.getToggleState('compPower')
      : null;

  // ---- REALTIME VST AUDIO TELEMETRY RECEIVER ----
  window.lastAudioTelemetryTime = 0;
  window.realtimeAudioMeters = {
    peakL: 0,
    peakR: 0,
    lufsI: -100,
    lufsM: -100,
    truePeakMax: -100,
    compGr: 0,
    limGr: 0,
    active: false
  };

  if (compGainReductionState) {
    compGainReductionState.valueChangedEvent.addListener(() => {
      const gainReduction = Number(compGainReductionState.getScaledValue());
      if (!Number.isFinite(gainReduction)) return;
      window.lastAudioTelemetryTime = Date.now();
      window.realtimeAudioMeters.compGr = gainReduction;
      window.realtimeAudioMeters.active = true;
    });
  }

  window.onAudioTelemetry = function(data) {
    if (!data) return;
    window.lastAudioTelemetryTime = Date.now();
    window.realtimeAudioMeters.peakL = data.peakL || 0;
    window.realtimeAudioMeters.peakR = data.peakR || 0;
    window.realtimeAudioMeters.lufsI = Number.isFinite(Number(data.lufsI)) ? Number(data.lufsI) : -100;
    window.realtimeAudioMeters.lufsM = Number.isFinite(Number(data.lufsM)) ? Number(data.lufsM) : -100;
    window.realtimeAudioMeters.truePeakMax = Number.isFinite(Number(data.truePeakMax)) ? Number(data.truePeakMax) : -100;
    window.realtimeAudioMeters.limGr = data.limGr || 0;
    window.realtimeAudioMeters.active = true;
  };

  const resetLoudnessMeter = document.getElementById('resetLoudnessMeter');
  resetLoudnessMeter?.addEventListener('click', () => {
    window.realtimeAudioMeters.lufsI = -100;
    window.realtimeAudioMeters.lufsM = -100;
    window.realtimeAudioMeters.truePeakMax = -100;
    if (juceBackend?.emitEvent)
      juceBackend.emitEvent('resetLoudnessMeasurement', {});
  });

  function getIsLiveAudioActive() {
    return (Date.now() - window.lastAudioTelemetryTime) < 500 && window.realtimeAudioMeters.active;
  }

  const dspModuleMap = {
    'eq': ['EQ'], 'comp': ['COMP'], 'limiter': ['LIM'], 'delay': ['DLY'], 'amp': ['AMP'],
    'drive': ['SAT'], 'reverb': ['VERB'], 'imager': ['IMG'], 'crusher': ['CRUSH'],
    'halftime': ['HALF'], 'modulation': ['MOD']
  };

  const rackCardIds = Object.keys(moduleColorMap);

  const graphicEqBands = [
    { uiId: 'eq31Hz',  dspId: 'eq_g31_gain',  label: '31',   phase: 0 },
    { uiId: 'eq63Hz',  dspId: 'eq_g63_gain',  label: '63',   phase: 1 },
    { uiId: 'eq125Hz', dspId: 'eq_g125_gain', label: '125',  phase: 2 },
    { uiId: 'eq250Hz', dspId: 'eq_g250_gain', label: '250',  phase: 3 },
    { uiId: 'eq500Hz', dspId: 'eq_g500_gain', label: '500',  phase: 4 },
    { uiId: 'eq1kHz',  dspId: 'eq_g1k_gain',  label: '1K',   phase: 5 },
    { uiId: 'eq2kHz',  dspId: 'eq_g2k_gain',  label: '2K',   phase: 6 },
    { uiId: 'eq4kHz',  dspId: 'eq_g4k_gain',  label: '4K',   phase: 7 },
    { uiId: 'eq8kHz',  dspId: 'eq_g8k_gain',  label: '8K',   phase: 8 },
    { uiId: 'eq16kHz', dspId: 'eq_g16k_gain', label: '16K',  phase: 9 }
  ];

  const uiToDspParamMap = {
    'compThresh': 'comp_thresh', 'compRatio': 'comp_ratio', 'compRelease': 'comp_release', 'compGain': 'comp_makeup', 'compMix': 'comp_mix',
    'limGain': 'lim_gain', 'limCeiling': 'lim_ceiling', 'limRelease': 'lim_release',
    'delayTime': 'dly_time', 'delayFeedback': 'dly_feedback', 'delayTone': 'dly_tone', 'delayMix': 'dly_mix',
    'ampGainK': 'amp_drive', 'ampBass': 'amp_bass', 'ampMid': 'amp_mid', 'ampTreble': 'amp_treble', 'ampMix': 'amp_mix',
    'driveGain': 'sat_drive', 'driveTone': 'sat_tone', 'driveMix': 'sat_mix',
    'revDecay': 'rev_decay', 'revSize': 'rev_size', 'revPreDelay': 'rev_predelay', 'revDamp': 'rev_damp', 'revMix': 'rev_mix',
    'imgWidth': 'img_width', 'imgXover': 'img_xover', 'imgPan': 'img_pan',
    'crushBits': 'crush_bits', 'crushRate': 'crush_rate', 'crushDrive': 'crush_drive', 'crushMix': 'crush_mix',
    'htWindow': 'ht_window', 'htSmooth': 'ht_smooth', 'htMix': 'ht_mix',
    'modRate': 'mod_rate', 'modDepth': 'mod_depth', 'modFeedback': 'mod_feedback', 'modMix': 'mod_mix',
    'modChorusOn': 'mod_chorus_on', 'modFlangerOn': 'mod_flanger_on', 'modFlangusOn': 'mod_flangus_on',
    'masterOut': 'master_out',
    ...Object.fromEntries(graphicEqBands.map(band => [band.uiId, band.dspId])),
    // power toggles mapped explicitly:
    'master_on': 'rack_on', 'eq_on': 'eq_on', 'comp_on': 'comp_on', 'limiter_on': 'lim_on', 'delay_on': 'dly_on',
    'amp_on': 'amp_on', 'drive_on': 'sat_on', 'reverb_on': 'rev_on', 'imager_on': 'img_on',
    'crusher_on': 'crush_on', 'halftime_on': 'ht_on', 'modulation_on': 'mod_on',
    // mode selectors:
    'compType': 'comp_type', 'compAttack': 'comp_attack', 'compKnee': 'comp_knee', 'compThrust': 'comp_thrust',
    'limArc': 'lim_autorel', 'limIsp': 'lim_truepeak',
    'ampChan': 'amp_preset', 'driveMode': 'sat_mode', 'revMode': 'rev_mode',
    'imgBassMono': 'img_bassmono', 'htSpeed': 'ht_speed', 'htBars': 'ht_bars',
    'crushDither': 'crush_mode'
  };

  const toggleGroupBindings = {
    eqRange: { values: [12, 6], uiOnly: true },
    compType: { values: [0, 1] },
    compAttack: { values: [0, 1, 2, 3, 4, 5, 6] },
    compKnee: { values: [0, 1, 2] },
    compThrust: { values: [0, 1, 2] },
    limArc: { values: [1, 0] },
    limIsp: { values: [1], toggle: true },
    delaySync: {
      values: [0, 1, 2],
      parameters: [
        [{ id: 'dly_sync', value: 0 }, { id: 'dly_pingpong', value: 0 }],
        [{ id: 'dly_sync', value: 0 }, { id: 'dly_pingpong', value: 1 }],
        [{ id: 'dly_sync', value: 1 }, { id: 'dly_pingpong', value: 0 }, { id: 'dly_div', value: 6 }]
      ]
    },
    ampChan: { values: [0, 1, 3, 2, 4, 5] },
    driveMode: { values: [0, 1, 2] },
    revMode: { values: [0, 1, 2] },
    imgBassMono: { values: [1, 0] },
    htSpeed: { values: [0, 1] },
    htBars: { values: [0, 1, 2], additional: [{ id: 'ht_sync', value: 1 }] },
    modChorusOn: { values: [1], toggle: true },
    modFlangerOn: { values: [1], toggle: true },
    modFlangusOn: { values: [1], toggle: true },
    crushDither: { values: [0, 1, 2] }
  };

  const dspToUiParamMap = Object.entries(uiToDspParamMap).reduce((reverseMap, [uiId, dspId]) => {
    if (!reverseMap[dspId]) reverseMap[dspId] = [];
    reverseMap[dspId].push(uiId);
    return reverseMap;
  }, {});

  const compRatioValues = [1.5, 2, 3, 4, 6, 10, 20];

  function makeGraphicEqPreset(overrides = {}) {
    return {
      ...Object.fromEntries(graphicEqBands.map(band => [band.uiId, 0])),
      ...overrides
    };
  }

  function migrateLegacyGraphicEqUiValues(values) {
    if (!values || typeof values !== 'object') return {};
    const migrated = { ...values };
    if (migrated.eq63Hz === undefined && migrated.eq60Hz !== undefined)
      migrated.eq63Hz = migrated.eq60Hz;
    if (migrated.eq16kHz === undefined && migrated.eq12kHz !== undefined)
      migrated.eq16kHz = migrated.eq12kHz;
    return migrated;
  }

  function toDspValue(paramId, value) {
    const numericValue = Number(value);
    if (!Number.isFinite(numericValue)) return null;

    if (paramId === 'compRatio') {
      let nearestIndex = 0;
      let nearestDistance = Infinity;
      compRatioValues.forEach((ratio, index) => {
        const distance = Math.abs(ratio - numericValue);
        if (distance < nearestDistance) {
          nearestDistance = distance;
          nearestIndex = index;
        }
      });
      return nearestIndex;
    }

    return numericValue;
  }

  function fromDspValue(paramId, value) {
    const numericValue = Number(value);
    if (!Number.isFinite(numericValue)) return null;

    if (paramId === 'compRatio') {
      const choiceIndex = Math.max(0, Math.min(compRatioValues.length - 1, Math.round(numericValue)));
      return compRatioValues[choiceIndex];
    }

    return numericValue;
  }

  // The DOM renders from its local defaults while the page is being created.
  // Those render passes must never write into APVTS: opening an editor is not
  // a parameter change. The bridge is enabled only after synchronous setup.
  let dspSyncEnabled = false;
  const latestParameterState = {};
  const activeDspParameterGestures = new Set();

  function emitDspParameter(dspId, value) {
    const numericValue = Number(value);
    if (!Number.isFinite(numericValue)) return;
    latestParameterState[dspId] = numericValue;
    if (!dspSyncEnabled) return;
    if (juceBackend?.emitEvent)
      juceBackend.emitEvent('setParameter', { id: dspId, value: numericValue });
  }

  function beginDspParameterGesture(paramId) {
    if (!dspSyncEnabled || !juceBackend?.emitEvent) return;
    const dspId = uiToDspParamMap[paramId] || paramId;
    if (activeDspParameterGestures.has(dspId)) return;
    activeDspParameterGestures.add(dspId);
    juceBackend.emitEvent('beginParameterGesture', { id: dspId });
  }

  function endDspParameterGesture(paramId) {
    const dspId = uiToDspParamMap[paramId] || paramId;
    if (!activeDspParameterGestures.delete(dspId)) return;
    if (juceBackend?.emitEvent)
      juceBackend.emitEvent('endParameterGesture', { id: dspId });
  }

  window.addEventListener('blur', () => {
    if (!juceBackend?.emitEvent) {
      activeDspParameterGestures.clear();
      return;
    }
    activeDspParameterGestures.forEach(dspId =>
      juceBackend.emitEvent('endParameterGesture', { id: dspId }));
    activeDspParameterGestures.clear();
  });

  function persistGraphicEqRange(rangeDb) {
    if (!dspSyncEnabled || !juceBackend?.emitEvent) return;
    juceBackend.emitEvent('setEqRange', { range: Number(rangeDb) === 6 ? 6 : 12 });
  }

  function syncParamToDSP(paramId, value) {
    if (!dspSyncEnabled) return;

    const dspId = uiToDspParamMap[paramId] || paramId;
    const dspValue = toDspValue(paramId, value);
    if (dspValue === null) return;
    emitDspParameter(dspId, dspValue);
  }

  function syncRackOrderToDSP() {
    if (!dspSyncEnabled) return;
    if (!gridContainer) return;

    ensureMasterAtEnd();
    const allSlots = Array.from(gridContainer.querySelectorAll('.sortable-slot[data-card-id]'));
    const visibleCards = allSlots
      .filter(slot => slot.style.display !== 'none')
      .map(slot => slot.dataset.cardId);
    const hiddenCards = allSlots
      .filter(slot => slot.style.display === 'none')
      .map(slot => slot.dataset.cardId);
    const dspOrder = allSlots.flatMap(slot => dspModuleMap[slot.dataset.cardId] || []);

    if (juceBackend?.emitEvent) {
      juceBackend.emitEvent('setRackOrder', { dspOrder, visibleCards, hiddenCards });
    }
  }

  // DOCK MODULE DEFINITIONS & TAB VISIBILITY CONTROLLER
  const dockModuleList = [
    { id: 'eq', name: 'STUDIO GRAPHIC EQ', color: '#c9824f' },
    { id: 'comp', name: 'COMPRESSOR', color: '#c99362' },
    { id: 'limiter', name: 'LIMITER', color: '#bf6d70' },
    { id: 'delay', name: 'TAPE DELAY', color: '#b29b69' },
    { id: 'amp', name: 'GUITAR AMP', color: '#789582' },
    { id: 'drive', name: 'SATURATION', color: '#bd754f' },
    { id: 'reverb', name: 'PLATE REVERB', color: '#718b9b' },
    { id: 'imager', name: 'STEREO IMAGER', color: '#82798f' },
    { id: 'crusher', name: 'BITCRUSHER', color: '#9c737c' },
    { id: 'halftime', name: 'HALFTIME', color: '#718197' },
    { id: 'modulation', name: 'MODULATION', color: '#817486' }
  ];

  const dockContainer = document.getElementById('dockTabsContainer');
  const miniCanvases = {};

  function updateDockTabVisibility(cardId) {
    if (cardId === 'master') {
      slotVisibility['master'] = true;
      const mSlot = gridContainer.querySelector('.sortable-slot[data-card-id="master"]');
      if (mSlot) mSlot.style.display = 'flex';
      return;
    }
    const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${cardId}"]`);
    const tab = document.querySelector(`.dock-tab[data-mod-id="${cardId}"]`);
    if (!slot || !tab) return;

    const isOnBoard = slot.style.display !== 'none';
    slotVisibility[cardId] = isOnBoard;
    tab.style.display = isOnBoard ? 'none' : 'flex';
  }

  // Apply subtle color accent borders to all unit cards on the board
  Object.keys(moduleColorMap).forEach(cardId => {
    const card = document.getElementById(`card-${cardId}`);
    if (card) {
      const cfg = moduleColorMap[cardId];
      card.style.borderTop = `3px solid ${cfg.color}`;
      card.style.boxShadow = `0 16px 32px rgba(0, 0, 0, 0.6), inset 0 1px 0 rgba(255, 255, 255, 0.1), 0 0 15px ${cfg.color}1e`;
    }
  });

  // ---- 2. POWER SWITCHES & MODULE BYPASS CONTROLLER ------------------------
  const powerButtons = document.querySelectorAll('.scifi-power-btn');
  const cardBypassState = {};

  function setCardBypassed(cardId, isBypassed, notifyDSP = false, refreshSignalFlow = true) {
    cardBypassState[cardId] = Boolean(isBypassed);

    const card = document.getElementById(`card-${cardId}`);
    const btn = document.querySelector(`.scifi-power-btn[data-card="${cardId}"]`);
    const led = document.getElementById(`led-${cardId}`);

    if (card && btn) {
      card.classList.toggle('bypassed', cardBypassState[cardId]);
      btn.classList.toggle('off', cardBypassState[cardId]);
      btn.textContent = cardBypassState[cardId] ? 'OFF' : 'PWR';
      if (led) led.classList.toggle('red', cardBypassState[cardId]);
    }

    if (notifyDSP) {
      if (cardId === 'comp' && nativeCompPowerState) {
        nativeCompPowerState.setValue(!cardBypassState[cardId]);
      } else {
        syncParamToDSP(cardId + '_on', cardBypassState[cardId] ? 0.0 : 1.0);
      }
    }
    if (refreshSignalFlow) updateSignalFlowSideRack();
  }

  if (nativeCompPowerState) {
    nativeCompPowerState.valueChangedEvent.addListener(() => {
      setCardBypassed('comp', !nativeCompPowerState.getValue(), false);
    });
  }

  powerButtons.forEach(btn => {
    const cardId = btn.dataset.card;
    // APVTS defaults the compressor to bypassed. Render that safe state until
    // the native attachment supplies the restored value; never paint a false
    // PWR indication while the DSP is actually off.
    const initiallyBypassed = cardId === 'comp' && nativeCompPowerState
      ? !nativeCompPowerState.getValue()
      : false;
    setCardBypassed(cardId, initiallyBypassed, false, false);

    btn.addEventListener('click', (e) => {
      e.stopPropagation();
      setCardBypassed(cardId, !cardBypassState[cardId], true);
    });
  });

  // ---- 3. MODE SELECTOR TOGGLE BUTTON GROUPS ------------------------------
  function setGraphicEqDisplayRange(rangeDb, notifyDSP = false) {
    const safeRange = Number(rangeDb) === 6 ? 6 : 12;
    document.querySelectorAll('.fader-track-slot[data-eq-band="true"]').forEach(control => {
      if (control.setDisplayRange) control.setDisplayRange(safeRange, notifyDSP);
    });
  }

  function selectGraphicEqRangeButton(rangeDb) {
    const safeRange = Number(rangeDb) === 6 ? 6 : 12;
    document.querySelectorAll('.scifi-toggle-btn[data-grp="eqRange"]').forEach((button, index) =>
      button.classList.toggle('active', index === (safeRange === 6 ? 1 : 0)));
  }

  document.querySelectorAll('.scifi-btn-group').forEach(group => {
    const btns = group.querySelectorAll('.scifi-toggle-btn');
    btns.forEach(btn => {
      btn.addEventListener('click', (e) => {
        e.stopPropagation();
        const groupId = btn.dataset.grp;
        const binding = toggleGroupBindings[groupId];
        const groupButtons = Array.from(document.querySelectorAll(`.scifi-toggle-btn[data-grp="${groupId}"]`));
        const index = groupButtons.indexOf(btn);

        if (binding?.toggle) {
          btn.classList.toggle('active');
          syncParamToDSP(groupId, btn.classList.contains('active') ? binding.values[index] : 0);
          return;
        }

        groupButtons.forEach(b => b.classList.remove('active'));
        btn.classList.add('active');

        if (!binding || binding.values[index] === undefined) return;
        if (binding.uiOnly) {
          if (groupId === 'eqRange') {
            setGraphicEqDisplayRange(binding.values[index], true);
            persistGraphicEqRange(binding.values[index]);
            saveCurrentSessionState();
          }
          return;
        }
        if (binding.parameters) {
          (binding.parameters[index] || []).forEach(parameter =>
            emitDspParameter(parameter.id, parameter.value));
          return;
        }
        syncParamToDSP(groupId, binding.values[index]);
        (binding.additional || []).forEach(parameter =>
          emitDspParameter(parameter.id, parameter.value));
      });
    });
  });

  // ---- 4. PRESET MODAL CONTROLLER -----------------------------------------

  const saveRackBtn = document.getElementById('saveRackBtn');
  const saveModal = document.getElementById('saveModal');
  const closeSaveModal = document.getElementById('closeSaveModal');
  const confirmSavePreset = document.getElementById('confirmSavePreset');

  if (saveRackBtn && saveModal) {
    saveRackBtn.addEventListener('click', () => saveModal.classList.add('open'));
  }
  if (closeSaveModal && saveModal) {
    closeSaveModal.addEventListener('click', () => saveModal.classList.remove('open'));
  }
  if (confirmSavePreset && saveModal) {
    confirmSavePreset.addEventListener('click', () => {
      const name = document.getElementById('presetNameInput')?.value?.trim() || '';
      const status = document.getElementById('presetSaveStatus');
      if (!name) {
        if (status) status.textContent = 'ENTER A PRESET NAME';
        return;
      }

      if (juceBackend?.emitEvent) {
        if (status) status.textContent = 'SAVING…';
        confirmSavePreset.disabled = true;
        juceBackend.emitEvent('savePreset', { name });
      } else {
        saveCurrentSessionState();
        if (status) status.textContent = `SAVED ${name.toUpperCase()} LOCALLY`;
        setTimeout(() => saveModal.classList.remove('open'), 500);
      }
    });
  }

  function applyPresetList(data) {
    const select = document.getElementById('presetSelect');
    if (!select) return;
    select.querySelector('optgroup[data-user-presets="true"]')?.remove();

    const presets = Array.isArray(data?.presets) ? data.presets : [];
    if (presets.length === 0) return;

    const group = document.createElement('optgroup');
    group.label = 'USER RACKS';
    group.dataset.userPresets = 'true';
    presets.forEach(preset => {
      const index = Number(preset?.index);
      if (!Number.isInteger(index)) return;
      const option = document.createElement('option');
      option.value = `user:${index}`;
      option.textContent = String(preset.name || `USER ${index}`);
      group.appendChild(option);
    });
    if (group.children.length > 0) select.appendChild(group);
  }

  function applyPresetSaveResult(data) {
    const status = document.getElementById('presetSaveStatus');
    if (confirmSavePreset) confirmSavePreset.disabled = false;
    if (data?.success) {
      if (status) status.textContent = `SAVED ${String(data.name || 'PRESET').toUpperCase()}`;
      setTimeout(() => saveModal?.classList.remove('open'), 650);
    } else if (status) {
      status.textContent = String(data?.message || 'SAVE FAILED').toUpperCase();
    }
  }

  // ---- 5. HYPER-REALISTIC 3D STUDIO VERTICAL FADER EQ ENGINE --------------
  const eqFaderDeck = document.getElementById('eqFaderDeck');
  if (eqFaderDeck) {
    const meterSegments = Array.from({ length: 16 }, (_, index) => {
      const segmentClass = index < 2 ? 'seg-red' : (index < 6 ? 'seg-amber' : 'seg-cyan');
      return `<div class="fader-led-seg ${segmentClass}"></div>`;
    }).join('');

    eqFaderDeck.innerHTML = graphicEqBands.map(band => `
      <div class="fader-channel">
        <span class="fader-val-badge" id="val-${band.uiId}">0.0dB</span>
        <div class="fader-groove-panel">
          <div class="fader-track-slot" data-fader="${band.uiId}" data-eq-band="true"
               data-min="-12" data-max="12" data-step="0.5" data-val="0"
               aria-label="${band.label} Hz gain">
            <div class="fader-zero-line"></div>
            <div class="fader-cap" id="cap-${band.uiId}">
              <div class="fader-cap-line"></div>
            </div>
          </div>
          <div class="fader-led-meter-bar" id="eqMeter-${band.uiId}">${meterSegments}</div>
        </div>
        <span class="fader-freq-lbl">${band.label}</span>
      </div>
    `).join('');
  }

  const faderElements = document.querySelectorAll('.fader-track-slot');
  const paramRegistry = {};

  function getParamVal(paramName, defaultVal) {
    if (paramRegistry[paramName]) return paramRegistry[paramName]();
    return defaultVal;
  }

  faderElements.forEach(slot => {
    const param = slot.dataset.fader;
    const absoluteMin = Number.parseFloat(slot.dataset.min);
    const absoluteMax = Number.parseFloat(slot.dataset.max);
    const step = Number.parseFloat(slot.dataset.step) || 0.5;
    let displayMin = absoluteMin;
    let displayMax = absoluteMax;
    let val = parseFloat(slot.dataset.val) || 0;

    const cap = document.getElementById(`cap-${param}`);
    const badge = document.getElementById(`val-${param}`);

    function updateFaderUI(notifyDSP = true) {
      val = Math.round((val - absoluteMin) / step) * step + absoluteMin;
      val = Math.min(absoluteMax, Math.max(absoluteMin, val));
      slot.dataset.val = val;

      const trackH = slot.clientHeight || 170;
      const capH = 18;
      const maxTravel = trackH - capH;

      const displayedValue = Math.min(displayMax, Math.max(displayMin, val));
      const pct = (displayedValue - displayMin) / (displayMax - displayMin);
      const topPx = (1 - pct) * maxTravel;

      if (cap) {
        cap.style.top = `${topPx}px`;
      }

      if (badge) {
        const sign = val > 0 ? '+' : '';
        badge.textContent = `${sign}${val.toFixed(1)}dB`;
      }
      if (notifyDSP && param) syncParamToDSP(param, val);
    }

    function setFaderValue(nextValue, notifyDSP = false) {
      const numericValue = Number(nextValue);
      if (!Number.isFinite(numericValue)) return;
      if (!notifyDSP && Math.abs(numericValue) > displayMax && displayMax < absoluteMax) {
        selectGraphicEqRangeButton(12);
        setGraphicEqDisplayRange(12, false);
        persistGraphicEqRange(12);
      }
      val = numericValue;
      updateFaderUI(notifyDSP);
    }

    function setFaderDisplayRange(rangeDb, notifyDSP = false) {
      const safeRange = Math.max(1, Math.min(Math.abs(absoluteMin), absoluteMax,
                                             Number(rangeDb) || 12));
      displayMin = -safeRange;
      displayMax = safeRange;
      const clampedValue = Math.min(displayMax, Math.max(displayMin, val));
      const valueChanged = Math.abs(clampedValue - val) > 1.0e-6;
      val = clampedValue;
      updateFaderUI(notifyDSP && valueChanged);
    }

    slot.updateUI = updateFaderUI;
    slot.setValue = setFaderValue;
    slot.setDisplayRange = setFaderDisplayRange;
    setTimeout(() => updateFaderUI(false), 20);
    window.addEventListener('resize', () => updateFaderUI(false));

    if (param) {
      paramRegistry[param] = () => val;
    }

    let isDraggingFader = false;

    function handleFaderMove(clientY) {
      const rect = slot.getBoundingClientRect();
      const trackH = rect.height;
      const capH = 18;
      const maxTravel = trackH - capH;

      let relativeY = clientY - rect.top - capH / 2;
      relativeY = Math.min(maxTravel, Math.max(0, relativeY));

      const pct = 1 - (relativeY / maxTravel);
      val = displayMin + pct * (displayMax - displayMin);
      
      if (Math.abs(val) < 0.4) val = 0;

      updateFaderUI();
    }

    function startFaderDrag(clientY) {
      if (isDraggingFader) return;
      isDraggingFader = true;
      if (param) beginDspParameterGesture(param);
      if (cap) cap.classList.add('active');
      handleFaderMove(clientY);
    }

    slot.addEventListener('mousedown', (e) => {
      e.stopPropagation();
      e.preventDefault();
      // Option-click on macOS and Alt-click on Windows both set altKey.
      // Route the reset through the normal gesture/APVTS path so hosts see it.
      if (e.button === 0 && e.altKey) {
        if (param) beginDspParameterGesture(param);
        val = Math.min(absoluteMax, Math.max(absoluteMin, 0));
        updateFaderUI(true);
        if (param) endDspParameterGesture(param);
        return;
      }
      startFaderDrag(e.clientY);
    });

    window.addEventListener('mousemove', (e) => {
      if (!isDraggingFader) return;
      e.preventDefault();
      handleFaderMove(e.clientY);
    });

    function finishFaderDrag() {
      if (isDraggingFader) {
        isDraggingFader = false;
        if (param) endDspParameterGesture(param);
        if (cap) cap.classList.remove('active');
      }
    }

    window.addEventListener('mouseup', finishFaderDrag);
    slot.addEventListener('touchstart', (e) => {
      if (e.touches.length !== 1) return;
      e.stopPropagation();
      e.preventDefault();
      startFaderDrag(e.touches[0].clientY);
    }, { passive: false });
    window.addEventListener('touchmove', (e) => {
      if (!isDraggingFader || e.touches.length !== 1) return;
      e.preventDefault();
      handleFaderMove(e.touches[0].clientY);
    }, { passive: false });
    window.addEventListener('touchend', finishFaderDrag);
    window.addEventListener('touchcancel', finishFaderDrag);
    window.addEventListener('blur', finishFaderDrag);

    slot.addEventListener('dblclick', () => {
      val = 0;
      updateFaderUI();
    });
  });

  // ---- 6. COLOR-CODED KNOB CAP ENGINE (DYNAMIC ACCENT PER MODULE) ----------
  const knobElements = document.querySelectorAll('.hw-rotary-knob');

  knobElements.forEach(knob => {
    const min = parseFloat(knob.dataset.min);
    const max = parseFloat(knob.dataset.max);
    let val = parseFloat(knob.dataset.val);
    let lastSyncedUiValue = Number.NaN;
    const step = parseFloat(knob.dataset.step) || 0;
    const discreteValuesText = (knob.dataset.values || '').trim();
    const discreteValues = discreteValuesText.length > 0
      ? discreteValuesText.split(',').map(Number).filter(Number.isFinite)
      : [];
    const choiceLabels = (knob.dataset.choices || '').split('|').filter(Boolean);
    const unit = knob.dataset.unit || '';
    const param = knob.dataset.param;
    const parsedSkew = Number.parseFloat(knob.dataset.skew);
    const skew = Number.isFinite(parsedSkew) && parsedSkew > 0 ? parsedSkew : 1;
    const parsedDefault = Number.parseFloat(knob.dataset.default);
    const hasExplicitDefault = Number.isFinite(parsedDefault);

    function clampProportion(proportion) {
      return Math.max(0, Math.min(1, proportion));
    }

    function valueToProportion(value) {
      if (max <= min) return 0;
      const linearProportion = clampProportion((value - min) / (max - min));
      return Math.pow(linearProportion, skew);
    }

    function proportionToValue(proportion) {
      const linearProportion = Math.pow(clampProportion(proportion), 1 / skew);
      return min + (max - min) * linearProportion;
    }

    // Detect parent card ID and resolve signature module color
    const cardSlot = knob.closest('.sortable-slot');
    const cardId = cardSlot ? cardSlot.dataset.cardId : null;
    const modConfig = cardId ? moduleColorMap[cardId] : null;
    const accentColor = modConfig ? modConfig.color : '#c9824f';

    const isMaster = knob.classList.contains('master-dial');

    const size = isMaster ? 72 : 60;
    const cx = size / 2;
    const cy = size / 2;
    const radius = isMaster ? 29 : 24;
    const circumference = 2 * Math.PI * radius;
    const maxArcLength = circumference * 0.75;
    const gapLength = circumference - maxArcLength;

    if (!knob.querySelector('.knob-svg-ring')) {
      const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
      svg.setAttribute('class', 'knob-svg-ring');
      svg.setAttribute('viewBox', `0 0 ${size} ${size}`);

      const track = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
      track.setAttribute('cx', cx);
      track.setAttribute('cy', cy);
      track.setAttribute('r', radius);
      track.setAttribute('fill', 'none');
      track.setAttribute('stroke', 'rgba(255, 255, 255, 0.08)');
      track.setAttribute('stroke-width', '3');
      track.setAttribute('stroke-dasharray', `${maxArcLength} ${gapLength}`);
      track.setAttribute('transform', `rotate(135 ${cx} ${cy})`);
      svg.appendChild(track);

      const arc = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
      arc.setAttribute('class', 'active-arc');
      arc.setAttribute('cx', cx);
      arc.setAttribute('cy', cy);
      arc.setAttribute('r', radius);
      arc.setAttribute('fill', 'none');
      arc.setAttribute('stroke', accentColor);
      arc.setAttribute('stroke-width', '3');
      arc.setAttribute('stroke-linecap', 'round');
      arc.setAttribute('transform', `rotate(135 ${cx} ${cy})`);
      svg.appendChild(arc);

      knob.appendChild(svg);
    }

    if (!knob.querySelector('.knob-cap')) {
      const cap = document.createElement('div');
      cap.className = 'knob-cap';
      const pointer = document.createElement('div');
      pointer.className = 'knob-pointer';
      pointer.style.background = accentColor;
      pointer.style.boxShadow = `0 0 8px ${accentColor}`;
      cap.appendChild(pointer);
      knob.appendChild(cap);
    }

    if (!knob.querySelector('.knob-val-tooltip')) {
      const tooltip = document.createElement('div');
      tooltip.className = 'knob-val-tooltip';
      tooltip.style.color = accentColor;
      tooltip.style.borderColor = accentColor;
      tooltip.style.boxShadow = `0 0 10px ${accentColor}66`;
      knob.appendChild(tooltip);
    }

    const activeArc = knob.querySelector('.active-arc');
    const pointer = knob.querySelector('.knob-pointer');
    const tooltip = knob.querySelector('.knob-val-tooltip');

    // Mouse/touch events are used deliberately here. JUCE's macOS WKWebView
    // can lose PointerEvent capture during a vertical drag, and transparent
    // native range controls are not consistently draggable in all hosts.
    knob.tabIndex = 0;
    knob.setAttribute('role', 'slider');
    knob.setAttribute('aria-label', `${param || 'Parameter'} knob`);
    knob.setAttribute('aria-valuemin', String(min));
    knob.setAttribute('aria-valuemax', String(max));

    function updateKnobUI(notifyDSP = true) {
      if (discreteValues.length > 0) {
        val = discreteValues.reduce((nearest, candidate) =>
          Math.abs(candidate - val) < Math.abs(nearest - val) ? candidate : nearest,
        discreteValues[0]);
      } else if (step > 0) {
        val = Math.round((val - min) / step) * step + min;
      }
      val = Math.min(max, Math.max(min, val));

      const discreteIndex = discreteValues.indexOf(val);
      const pct = discreteIndex >= 0
        ? (discreteValues.length > 1 ? discreteIndex / (discreteValues.length - 1) : 0)
        : valueToProportion(val);
      const startAngle = -135;
      const endAngle = 135;
      const currentAngle = startAngle + pct * (endAngle - startAngle);

      if (pointer) {
        pointer.style.transform = `rotate(${currentAngle}deg)`;
        pointer.style.background = accentColor;
        pointer.style.boxShadow = `0 0 8px ${accentColor}`;
      }

      if (activeArc) {
        const activeLength = maxArcLength * pct;
        const remainingLength = circumference - activeLength;
        activeArc.setAttribute('stroke', accentColor);
        activeArc.setAttribute('stroke-dasharray', `${activeLength.toFixed(3)} ${remainingLength.toFixed(3)}`);
        activeArc.setAttribute('stroke-dashoffset', '0');
      }

      if (tooltip) {
        const displayVal = discreteIndex >= 0 && choiceLabels[discreteIndex]
          ? choiceLabels[discreteIndex]
          : `${val.toFixed(1)}${unit}`;
        tooltip.textContent = displayVal;
        tooltip.style.color = accentColor;
        tooltip.style.borderColor = accentColor;
        tooltip.style.boxShadow = `0 0 10px ${accentColor}66`;
      }
      knob.dataset.val = val;
      knob.setAttribute('aria-valuenow', String(val));
      knob.setAttribute('aria-valuetext', tooltip ? tooltip.textContent : String(val));
      const changedSinceLastSync = !Number.isFinite(lastSyncedUiValue)
        || Math.abs(val - lastSyncedUiValue) > 1.0e-9;
      if (notifyDSP && param && changedSinceLastSync) {
        syncParamToDSP(param, val);
      }
      lastSyncedUiValue = val;
    }

    function setKnobValue(nextValue, notifyDSP = false) {
      const numericValue = Number(nextValue);
      if (!Number.isFinite(numericValue)) return;
      if (notifyDSP) beginControlGesture();
      val = numericValue;
      updateKnobUI(notifyDSP);
      if (notifyDSP) finishControlGesture();
    }

    knob.updateUI = updateKnobUI;
    knob.setValue = setKnobValue;
    updateKnobUI(false);

    if (param) {
      paramRegistry[param] = () => val;
    }

    let isControlGesture = false;
    let isMouseDragging = false;
    let activeTouchId = null;
    let dragStartX = 0;
    let dragStartY = 0;
    let dragStartProportion = 0;
    let pointerStartChoiceIndex = 0;
    let pointerPixelsForFullTravel = 180;
    let pointerPixelsPerChoice = 14;

    function beginControlGesture() {
      if (isControlGesture) return;
      isControlGesture = true;
      knob.classList.add('active');
      if (param) beginDspParameterGesture(param);
    }

    function finishControlGesture() {
      if (!isControlGesture) return;
      isControlGesture = false;
      knob.classList.remove('active');
      if (param) endDspParameterGesture(param);
    }

    function startDrag(clientX, clientY, fineControl) {
      dragStartX = clientX;
      dragStartY = clientY;
      dragStartProportion = valueToProportion(val);
      pointerStartChoiceIndex = Math.max(0, discreteValues.indexOf(val));
      pointerPixelsForFullTravel = fineControl ? 720 : 180;
      pointerPixelsPerChoice = fineControl ? 36 : 14;
      beginControlGesture();
    }

    function moveDrag(clientX, clientY) {
      const deltaX = clientX - dragStartX;
      const deltaY = dragStartY - clientY;

      // Rotary controls conventionally respond to vertical motion. Horizontal
      // motion is accepted too, which keeps dragging predictable in embedded
      // webviews that occasionally coalesce one pointer axis.
      const primaryDelta = Math.abs(deltaY) >= Math.abs(deltaX) ? deltaY : deltaX;
      if (!Number.isFinite(primaryDelta) || primaryDelta === 0) return;

      if (discreteValues.length > 0) {
        const choiceIndex = Math.max(0, Math.min(discreteValues.length - 1,
          pointerStartChoiceIndex + Math.round(primaryDelta / pointerPixelsPerChoice)));
        val = discreteValues[choiceIndex];
      } else {
        const nextProportion = clampProportion(
          dragStartProportion + primaryDelta / pointerPixelsForFullTravel);
        val = proportionToValue(nextProportion);
      }

      updateKnobUI(true);
    }

    knob.addEventListener('mousedown', e => {
      if (e.button !== 0 || isMouseDragging || activeTouchId !== null) return;
      e.stopPropagation();
      if (e.altKey) {
        e.preventDefault();
        // Option on macOS and Alt on Windows share MouseEvent.altKey. Values
        // whose legal range excludes zero are clamped/snapped by updateKnobUI.
        setKnobValue(0, true);
        return;
      }
      isMouseDragging = true;
      startDrag(e.clientX, e.clientY, e.shiftKey);
    });

    window.addEventListener('mousemove', e => {
      if (!isMouseDragging) return;
      moveDrag(e.clientX, e.clientY);
    });

    function finishMouseDrag() {
      if (!isMouseDragging) return;
      isMouseDragging = false;
      finishControlGesture();
    }

    window.addEventListener('mouseup', finishMouseDrag);

    knob.addEventListener('touchstart', e => {
      if (activeTouchId !== null || isMouseDragging || e.changedTouches.length === 0) return;
      const touch = e.changedTouches[0];
      e.stopPropagation();
      e.preventDefault();
      activeTouchId = touch.identifier;
      startDrag(touch.clientX, touch.clientY, false);
    }, { passive: false });

    window.addEventListener('touchmove', e => {
      if (activeTouchId === null) return;
      const touch = Array.from(e.changedTouches).find(item => item.identifier === activeTouchId);
      if (!touch) return;
      e.preventDefault();
      moveDrag(touch.clientX, touch.clientY);
    }, { passive: false });

    function finishTouchDrag(e) {
      if (activeTouchId === null) return;
      const touchEnded = Array.from(e.changedTouches)
        .some(item => item.identifier === activeTouchId);
      if (!touchEnded) return;
      activeTouchId = null;
      finishControlGesture();
    }

    window.addEventListener('touchend', finishTouchDrag);
    window.addEventListener('touchcancel', finishTouchDrag);

    knob.addEventListener('keydown', e => {
      let nextValue = null;
      if (e.key === 'Home') nextValue = min;
      if (e.key === 'End') nextValue = max;

      const direction = (e.key === 'ArrowUp' || e.key === 'ArrowRight') ? 1
        : ((e.key === 'ArrowDown' || e.key === 'ArrowLeft') ? -1 : 0);
      if (direction !== 0) {
        if (discreteValues.length > 0) {
          const currentIndex = Math.max(0, discreteValues.indexOf(val));
          const nextIndex = Math.max(0, Math.min(discreteValues.length - 1,
            currentIndex + direction));
          nextValue = discreteValues[nextIndex];
        } else {
          nextValue = val + direction * (step > 0 ? step : (max - min) / 100);
        }
      }

      if (nextValue === null) return;
      e.stopPropagation();
      e.preventDefault();
      setKnobValue(nextValue, true);
    });

    knob.addEventListener('wheel', e => {
      const direction = e.deltaY < 0 ? 1 : -1;
      let nextValue;
      if (discreteValues.length > 0) {
        const currentIndex = Math.max(0, discreteValues.indexOf(val));
        const nextIndex = Math.max(0, Math.min(discreteValues.length - 1,
          currentIndex + direction));
        nextValue = discreteValues[nextIndex];
      } else {
        const normalStep = step > 0 ? step : (max - min) / 100;
        nextValue = val + direction * normalStep * (e.shiftKey ? 0.25 : 1);
      }

      e.stopPropagation();
      e.preventDefault();
      setKnobValue(nextValue, true);
    }, { passive: false });

    knob.addEventListener('dblclick', e => {
      e.stopPropagation();
      e.preventDefault();
      beginControlGesture();
      val = hasExplicitDefault ? parsedDefault : (min + max) / 2;
      updateKnobUI(true);
      finishControlGesture();
    });

    function cancelControlInteraction() {
      isMouseDragging = false;
      activeTouchId = null;
      finishControlGesture();
    }

    knob.addEventListener('blur', cancelControlInteraction);
    window.addEventListener('blur', cancelControlInteraction);
  });

  // ---- 7. SortableJS Drag & Drop Engine (MASTER PERMANENTLY LOCKED AT END) --

  function ensureMasterAtEnd() {
    if (!gridContainer) return;
    gridContainer.querySelectorAll('.flow-node-item, .flow-arrow-connector').forEach(orphan => orphan.remove());

    const masterSlots = Array.from(gridContainer.querySelectorAll('.sortable-slot[data-card-id="master"]'));
    if (masterSlots.length > 0) {
      for (let i = 1; i < masterSlots.length; i++) {
        masterSlots[i].remove();
      }
      const mSlot = masterSlots[0];
      mSlot.style.display = 'flex';
      gridContainer.appendChild(mSlot);
      slotVisibility['master'] = true;
    }
  }

  if (gridContainer && window.Sortable) {
    Sortable.create(gridContainer, {
      animation: 150,
      handle: '.drag-handle',
      filter: '.locked-master-slot',
      preventOnFilter: false,
      ghostClass: 'sortable-ghost',
      dragClass: 'sortable-drag',
      onEnd: function () {
        ensureMasterAtEnd();
        updateSignalFlowSideRack();
        saveCurrentSessionState();
        syncRackOrderToDSP();
      }
    });
  }

  // ---- REALTIME DAW SESSION STATE SERIALIZATION & RESTORATION ENGINE ----
  function saveCurrentSessionState() {
    if (!gridContainer) return;
    const activeBoardSlots = Array.from(gridContainer.querySelectorAll('.sortable-slot'))
      .filter(slot => slot.style.display !== 'none')
      .map(slot => slot.dataset.cardId);

    const knobValues = {};
    document.querySelectorAll('.hw-rotary-knob').forEach(k => {
      const p = k.dataset.param;
      if (p) knobValues[p] = parseFloat(k.dataset.val);
    });

    const faderValues = {};
    document.querySelectorAll('.fader-track-slot').forEach(f => {
      const p = f.dataset.fader;
      if (p) faderValues[p] = parseFloat(f.dataset.val);
    });

    const toggleStates = {};
    document.querySelectorAll('.scifi-btn-group').forEach(grp => {
      const activeBtn = grp.querySelector('.scifi-toggle-btn.active');
      if (activeBtn && activeBtn.dataset.grp) {
        toggleStates[activeBtn.dataset.grp] = activeBtn.textContent;
      }
    });

    const sessionData = {
      boardModules: activeBoardSlots,
      knobValues,
      faderValues,
      toggleStates,
      powerStates: { ...cardBypassState }
    };

    try {
      localStorage.setItem('cuerack_daw_session_state', JSON.stringify(sessionData));
    } catch(e) {}
  }

  function restoreSessionState() {
    try {
      const raw = localStorage.getItem('cuerack_daw_session_state');
      if (!raw) return;
      const data = JSON.parse(raw);
      if (!data || !data.boardModules || data.boardModules.length <= 1) return;

      // 1. Hide all non-master slots initially
      document.querySelectorAll('.sortable-slot').forEach(slot => {
        if (slot.dataset.cardId !== 'master') slot.style.display = 'none';
      });

      // 2. Restore active board modules in order
      data.boardModules.forEach(modId => {
        if (modId === 'master') return;
        const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${modId}"]`);
        if (slot) {
          slot.style.display = 'flex';
          gridContainer.appendChild(slot);
        }
      });
      ensureMasterAtEnd();

      // 3. Restore Knob Values
      if (data.knobValues) {
        document.querySelectorAll('.hw-rotary-knob').forEach(k => {
          const p = k.dataset.param;
          if (p && data.knobValues[p] !== undefined) {
            if (k.setValue) k.setValue(data.knobValues[p], false);
          }
        });
      }

      // 4. Restore Fader Values
      if (data.faderValues) {
        const restoredFaderValues = migrateLegacyGraphicEqUiValues(data.faderValues);
        document.querySelectorAll('.fader-track-slot').forEach(f => {
          const p = f.dataset.fader;
          if (p && restoredFaderValues[p] !== undefined) {
            if (f.setValue) f.setValue(restoredFaderValues[p], false);
          }
        });
      }

      // 5. Restore Toggle States
      if (data.toggleStates) {
        document.querySelectorAll('.scifi-btn-group').forEach(grp => {
          const btns = grp.querySelectorAll('.scifi-toggle-btn');
          if (btns.length > 0) {
            const grpId = btns[0].dataset.grp;
            const savedTxt = data.toggleStates[grpId];
            if (savedTxt) {
              btns.forEach(b => {
                if (b.textContent === savedTxt) b.classList.add('active');
                else b.classList.remove('active');
              });
            }
          }
        });

        const restoredEqRange = data.toggleStates.eqRange === '±6dB FINE' ? 6 : 12;
        selectGraphicEqRangeButton(restoredEqRange);
        setGraphicEqDisplayRange(restoredEqRange, false);
      }

      // 6. Restore Power Bypass States
      if (data.powerStates) {
        Object.keys(data.powerStates).forEach(cardId => {
          setCardBypassed(cardId, data.powerStates[cardId], false, false);
        });
      }

      // 7. Update Tab Visibilities & Side Rack
      document.querySelectorAll('.sortable-slot').forEach(slot => {
        updateDockTabVisibility(slot.dataset.cardId);
      });
      updateSignalFlowSideRack();
      syncRackOrderToDSP();
    } catch(e) {}
  }

  if (dockContainer) {
    dockContainer.innerHTML = '';
    dockModuleList.forEach(mod => {
      const tab = document.createElement('div');
      tab.className = 'dock-tab';
      tab.dataset.modId = mod.id;

      tab.innerHTML = `
        <canvas class="dock-tab-canvas" id="miniCanvas_${mod.id}" width="86" height="25"></canvas>
        <span class="dock-tab-label" style="color: ${mod.color};">+ ${mod.name}</span>
      `;

      tab.addEventListener('click', () => {
        const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${mod.id}"]`);
        if (slot) {
          slot.style.display = 'flex';
          setCardBypassed(mod.id, false, true, false);
          ensureMasterAtEnd();
          updateDockTabVisibility(mod.id);
          updateSignalFlowSideRack();
          saveCurrentSessionState();
          syncRackOrderToDSP();
        }
      });

      dockContainer.appendChild(tab);
      const mCanvas = tab.querySelector('canvas');
      if (mCanvas) {
        miniCanvases[mod.id] = { canvas: mCanvas, ctx: mCanvas.getContext('2d'), color: mod.color };
      }
    });
  }


  // ---- SYSTEM MATRIX PRESET LOADER ENGINE ----
  const presets = {
    'empty': {
      boardModules: ['master'],
      knobValues: { masterOut: -0.5 },
      faderValues: makeGraphicEqPreset(),
      toggleStates: {},
      powerStates: { eq: false, comp: false, limiter: false, delay: false, amp: false, drive: false, reverb: false, imager: false, crusher: false, halftime: false, modulation: false, master: false }
    },
    'mix_glue': {
      boardModules: ['eq', 'comp', 'imager', 'limiter', 'master'],
      knobValues: { compThresh: -12, compRatio: 2, compRelease: 0.3, compGain: 1.0, compMix: 80, imgWidth: 112, imgXover: 120, limGain: 1.0, limCeiling: -0.8, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset({ eq63Hz: 0.5, eq250Hz: -0.5, eq1kHz: 0.5, eq4kHz: 0.5, eq16kHz: 1.0 }),
      toggleStates: { compType: 'API VCA', compAttack: '10', compKnee: 'SOFT', compThrust: 'MED' },
      powerStates: { eq: false, comp: false, imager: false, limiter: false, master: false }
    },
    'vocal_front': {
      boardModules: ['eq', 'comp', 'delay', 'reverb', 'limiter', 'master'],
      knobValues: { compThresh: -18, compRatio: 3, compRelease: 0.22, compGain: 2.0, compMix: 90, delayTime: 350, delayFeedback: 18, delayTone: 4800, delayMix: 10, revSize: 38, revDecay: 1.6, revPreDelay: 42, revDamp: 62, revMix: 12, limGain: 0.5, limCeiling: -0.8, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset({ eq250Hz: -2.0, eq4kHz: 1.5, eq16kHz: 2.0 }),
      toggleStates: { compType: 'API VCA', compAttack: '3', compKnee: 'SOFT', compThrust: 'MED', revMode: 'EMT 140 WARM' },
      powerStates: { eq: false, comp: false, delay: false, reverb: false, limiter: false, master: false }
    },
    'drum_knock': {
      boardModules: ['eq', 'comp', 'crusher', 'limiter', 'master'],
      knobValues: { compThresh: -14, compRatio: 4, compRelease: 0.12, compGain: 2.0, compMix: 72, crushBits: 14, crushRate: 1, crushDrive: 4, crushMix: 16, limGain: 1.5, limCeiling: -0.5, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset({ eq63Hz: 2.0, eq250Hz: -1.0, eq1kHz: 1.5, eq16kHz: 0.5 }),
      toggleStates: { compType: 'API VCA', compAttack: '10', compKnee: 'MED', compThrust: 'LOUD', crushDither: 'SP-1200' },
      powerStates: { eq: false, comp: false, crusher: false, limiter: false, master: false }
    },
    'bass_control': {
      boardModules: ['eq', 'amp', 'comp', 'imager', 'limiter', 'master'],
      knobValues: { ampGainK: 7, ampBass: 1.5, ampMid: -1.5, ampTreble: -2, ampMix: 22, compThresh: -10, compRatio: 3, compRelease: 0.18, compGain: 0, compMix: 75, imgWidth: 100, imgXover: 150, limGain: 1.0, limCeiling: -0.8, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset({ eq63Hz: 1.5, eq250Hz: -1.0 }),
      toggleStates: { ampChan: 'BRIT PLEXI', compType: 'API VCA', compAttack: '3', compKnee: 'MED', compThrust: 'LOUD' },
      powerStates: { eq: false, amp: false, comp: false, imager: false, limiter: false, master: false }
    },
    'sample_dust': {
      boardModules: ['crusher', 'delay', 'reverb', 'eq', 'master'],
      knobValues: { crushBits: 10, crushRate: 3, crushDrive: 5, crushMix: 34, delayTime: 280, delayFeedback: 28, delayTone: 3200, delayMix: 18, revSize: 32, revDecay: 1.2, revDamp: 72, revMix: 14, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset({ eq250Hz: -1.0, eq16kHz: -2.0 }),
      toggleStates: { crushDither: 'SP-1200', revMode: 'EMT 140 WARM' },
      powerStates: { crusher: false, delay: false, reverb: false, eq: false, master: false }
    },
    'half_cloud': {
      boardModules: ['halftime', 'modulation', 'delay', 'reverb', 'imager', 'master'],
      knobValues: { htWindow: 350, htSmooth: 36, htMix: 82, modRate: 0.28, modDepth: 42, modMix: 24, delayTime: 420, delayFeedback: 36, delayTone: 4200, delayMix: 22, revSize: 72, revDecay: 5.5, revDamp: 58, revMix: 30, imgWidth: 128, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset(),
      dspValues: { mod_chorus_on: 1, mod_flanger_on: 0, mod_flangus_on: 0 },
      toggleStates: { htSpeed: '1/2 SPEED', htBars: '1 BAR', revMode: 'DATTORRO 3D' },
      powerStates: { halftime: false, modulation: false, delay: false, reverb: false, imager: false, master: false }
    },
    'wide_motion': {
      boardModules: ['modulation', 'delay', 'imager', 'master'],
      knobValues: { modRate: 0.45, modDepth: 38, modFeedback: 40, modMix: 28, delayTime: 320, delayFeedback: 22, delayMix: 14, imgWidth: 142, imgXover: 130, masterOut: -0.5 },
      faderValues: makeGraphicEqPreset(),
      dspValues: { mod_chorus_on: 0, mod_flanger_on: 0, mod_flangus_on: 1 },
      toggleStates: {},
      powerStates: { modulation: false, delay: false, imager: false, master: false }
    }
  };

  const presetSelect = document.getElementById('presetSelect');
  if (presetSelect) {
    presetSelect.addEventListener('change', () => {
      const presetKey = presetSelect.value;
      if (presetKey.startsWith('user:')) {
        const index = Number(presetKey.slice(5));
        if (Number.isInteger(index) && juceBackend?.emitEvent)
          juceBackend.emitEvent('loadPreset', { index });
        return;
      }
      const presetData = presets[presetKey];
      if (!presetData) return;

      document.querySelectorAll('.sortable-slot').forEach(slot => {
        if (slot.dataset.cardId !== 'master') slot.style.display = 'none';
      });

      presetData.boardModules.forEach(modId => {
        if (modId === 'master') return;
        const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${modId}"]`);
        if (slot) {
          slot.style.display = 'flex';
          gridContainer.appendChild(slot);
        }
      });
      ensureMasterAtEnd();

      if (presetData.knobValues) {
        document.querySelectorAll('.hw-rotary-knob').forEach(k => {
          const p = k.dataset.param;
          if (p && presetData.knobValues[p] !== undefined) {
            if (k.setValue) k.setValue(presetData.knobValues[p], true);
          }
        });
      }

      if (presetData.faderValues) {
        document.querySelectorAll('.fader-track-slot').forEach(f => {
          const p = f.dataset.fader;
          if (p && presetData.faderValues[p] !== undefined) {
            if (f.setValue) f.setValue(presetData.faderValues[p], true);
          }
        });
      }

      if (presetData.dspValues) {
        Object.entries(presetData.dspValues).forEach(([dspId, value]) =>
          emitDspParameter(dspId, value));
      }

      if (presetData.toggleStates) {
        document.querySelectorAll('.scifi-btn-group').forEach(grp => {
          const btns = grp.querySelectorAll('.scifi-toggle-btn');
          if (btns.length > 0) {
            const grpId = btns[0].dataset.grp;
            const savedTxt = presetData.toggleStates[grpId];
            if (savedTxt) {
              let selectedIndex = -1;
              btns.forEach((b, index) => {
                const isSelected = b.textContent === savedTxt;
                b.classList.toggle('active', isSelected);
                if (isSelected) selectedIndex = index;
              });

              const binding = toggleGroupBindings[grpId];
              if (binding && selectedIndex >= 0) {
                if (binding.parameters) {
                  (binding.parameters[selectedIndex] || []).forEach(parameter =>
                    emitDspParameter(parameter.id, parameter.value));
                } else if (!binding.uiOnly && binding.values[selectedIndex] !== undefined) {
                  syncParamToDSP(grpId, binding.values[selectedIndex]);
                  (binding.additional || []).forEach(parameter =>
                    emitDspParameter(parameter.id, parameter.value));
                }
              }
            }
          }
        });
      }

      rackCardIds.forEach(cardId => {
        const isVisible = presetData.boardModules.includes(cardId);
        const isBypassed = !isVisible || (presetData.powerStates?.[cardId] ?? false);
        setCardBypassed(cardId, isBypassed, true, false);
      });

      document.querySelectorAll('.sortable-slot').forEach(slot => {
        updateDockTabVisibility(slot.dataset.cardId);
      });
      updateSignalFlowSideRack();
      saveCurrentSessionState();
      syncRackOrderToDSP();
    });
  }

  // ---- 8. SIGNAL FLOW SIDE RACK TELEMETRY & DRAG REORDERING ENGINE ----------
  const sideRack = document.getElementById('signalFlowSideRack');
  const toggleSideRackBtn = document.getElementById('toggleSideRackBtn');
  const toggleSideRackHeaderBtn = document.getElementById('toggleSideRackHeaderBtn');
  const flowChainList = document.getElementById('flowChainList');
  let flowChainSortable = null;
  let flowDragActive = false;

  function toggleSideRack() {
    if (!sideRack) return;
    const isCollapsed = sideRack.classList.toggle('collapsed');
    if (toggleSideRackBtn) {
      toggleSideRackBtn.textContent = isCollapsed ? '▶' : '◀';
    }
  }

  if (toggleSideRackBtn) toggleSideRackBtn.addEventListener('click', toggleSideRack);
  if (toggleSideRackHeaderBtn) toggleSideRackHeaderBtn.addEventListener('click', toggleSideRack);

  function saveAndSyncOrder() {
    ensureMasterAtEnd();
    saveCurrentSessionState();
    updateSignalFlowSideRack();
    syncRackOrderToDSP();
  }

  function enableFlowChainDragging(effectsList) {
    if (!effectsList || !window.Sortable) return;

    flowChainSortable = Sortable.create(effectsList, {
      animation: 150,
      handle: '.flow-drag-grip',
      draggable: '.flow-node-item[data-flow-node-id]',
      ghostClass: 'flow-sortable-ghost',
      chosenClass: 'flow-sortable-chosen',
      dragClass: 'flow-sortable-drag',
      touchStartThreshold: 3,
      onStart: function () {
        flowDragActive = true;
        effectsList.classList.add('is-reordering');
      },
      onEnd: function (event) {
        effectsList.classList.remove('is-reordering');

        // Keep the following click from opening the module after a drag.
        window.setTimeout(() => { flowDragActive = false; }, 0);
        if (event.oldIndex === event.newIndex) return;

        const orderedCardIds = Array.from(effectsList.querySelectorAll('.flow-node-item[data-flow-node-id]'))
          .map(node => node.dataset.flowNodeId);
        const masterSlot = gridContainer.querySelector('.sortable-slot[data-card-id="master"]');

        orderedCardIds.forEach(cardId => {
          const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${cardId}"]`);
          if (slot) gridContainer.insertBefore(slot, masterSlot || null);
        });

        ensureMasterAtEnd();
        saveCurrentSessionState();
        syncRackOrderToDSP();

        // Rebuild on the next frame so Sortable can finish its drop cleanup.
        window.requestAnimationFrame(updateSignalFlowSideRack);
      }
    });
  }

  function updateSignalFlowSideRack() {
    if (!flowChainList || !gridContainer) return;
    if (flowChainSortable) {
      flowChainSortable.destroy();
      flowChainSortable = null;
    }
    flowChainList.innerHTML = '';
    ensureMasterAtEnd();

    const allSlots = Array.from(gridContainer.querySelectorAll('.sortable-slot')).filter(slot => slot.style.display !== 'none');
    const fxSlots = allSlots.filter(slot => slot.dataset.cardId && slot.dataset.cardId !== 'master');
    const masterSlot = gridContainer.querySelector('.sortable-slot[data-card-id="master"]');

    const emptyHelper = document.getElementById('emptyRackHelper');
    if (emptyHelper) {
      emptyHelper.style.display = (fxSlots.length === 0) ? 'flex' : 'none';
    }

    // 1. STATIC INPUT HEADER NODE
    const inNode = document.createElement('div');
    inNode.className = 'flow-node-item static-node';
    inNode.style.borderLeft = '3px solid var(--sf-cyan)';
    inNode.innerHTML = `
      <div class="flow-node-left">
        <span class="flow-node-idx">IN</span>
        <span class="flow-node-name" style="color: var(--sf-cyan);">AUDIO INPUT</span>
      </div>
      <span class="flow-node-tag" style="background: rgba(201,130,79,0.15); color: var(--sf-cyan); border: 1px solid rgba(201,130,79,0.3);">RAW</span>
    `;
    flowChainList.appendChild(inNode);

    const inConn = document.createElement('div');
    inConn.className = 'flow-arrow-connector static-node';
    inConn.textContent = '▼ ▼ ▼';
    flowChainList.appendChild(inConn);

    // 2. REORDERABLE FX MODULE NODES
    const effectsList = document.createElement('div');
    effectsList.className = 'flow-effects-list';
    flowChainList.appendChild(effectsList);

    fxSlots.forEach((slot, idx) => {
      const cardId = slot.dataset.cardId;
      const modInfo = moduleColorMap[cardId] || { name: cardId.toUpperCase(), color: '#c9824f', category: 'DSP' };
      const isBypassed = cardBypassState[cardId];

      const node = document.createElement('div');
      node.className = `flow-node-item ${isBypassed ? 'bypassed' : ''}`;
      node.dataset.flowNodeId = cardId;
      node.title = 'Drag the grip to reorder this module';
      node.style.borderLeft = `3px solid ${isBypassed ? 'var(--sf-magenta)' : modInfo.color}`;

      node.innerHTML = `
        <div class="flow-node-left">
          <span class="flow-drag-grip" aria-hidden="true">
            <i></i><i></i><i></i><i></i><i></i><i></i>
          </span>
          <span class="flow-node-idx">${String(idx + 1).padStart(2, '0')}</span>
          <span class="flow-node-name" style="color: ${isBypassed ? 'var(--sf-text-muted)' : '#ffffff'}">${modInfo.name}</span>
        </div>
        <span class="flow-node-tag" style="background: ${modInfo.color}22; color: ${modInfo.color}; border: 1px solid ${modInfo.color}55;">${modInfo.category}</span>
      `;

      node.addEventListener('click', event => {
        if (flowDragActive || event.target.closest('.flow-drag-grip')) return;
        const card = document.getElementById(`card-${cardId}`);
        if (card) {
          card.scrollIntoView({ behavior: 'smooth', block: 'center' });
          card.style.borderColor = modInfo.color;
          card.style.boxShadow = `0 0 40px ${modInfo.color}`;
          setTimeout(() => {
            card.style.borderColor = '';
            card.style.boxShadow = `0 16px 32px rgba(0, 0, 0, 0.6), inset 0 1px 0 rgba(255, 255, 255, 0.1), 0 0 15px ${modInfo.color}1e`;
          }, 1200);
        }
      });

      node.addEventListener('mouseenter', () => {
        const card = document.getElementById(`card-${cardId}`);
        if (card) {
          card.style.borderColor = modInfo.color;
          card.style.boxShadow = `0 0 30px ${modInfo.color}66`;
        }
      });
      node.addEventListener('mouseleave', () => {
        const card = document.getElementById(`card-${cardId}`);
        if (card) {
          card.style.borderColor = '';
          card.style.boxShadow = `0 16px 32px rgba(0, 0, 0, 0.6), inset 0 1px 0 rgba(255, 255, 255, 0.1), 0 0 15px ${modInfo.color}1e`;
        }
      });

      effectsList.appendChild(node);
    });

    enableFlowChainDragging(effectsList);

    // 3. PERMANENT SINGLE MASTER TELEMETRY NODE AT END
    if (masterSlot) {
      masterSlot.style.display = 'flex';
      slotVisibility['master'] = true;

      const mConn = document.createElement('div');
      mConn.className = 'flow-arrow-connector static-node';
      mConn.textContent = '▼ ▼ ▼';
      flowChainList.appendChild(mConn);

      const modInfo = moduleColorMap['master'];
      const isBypassed = cardBypassState['master'];

      const mNode = document.createElement('div');
      mNode.className = `flow-node-item static-node ${isBypassed ? 'bypassed' : ''}`;
      mNode.dataset.flowNodeId = 'master';
      mNode.style.borderLeft = `3px solid ${isBypassed ? 'var(--sf-magenta)' : modInfo.color}`;
      mNode.innerHTML = `
        <div class="flow-node-left">
          <span class="flow-node-idx">END</span>
          <span class="flow-node-name" style="color: ${isBypassed ? 'var(--sf-text-muted)' : '#ffffff'}">${modInfo.name}</span>
        </div>
        <span class="flow-node-tag" style="background: ${modInfo.color}22; color: ${modInfo.color}; border: 1px solid ${modInfo.color}55;">${modInfo.category}</span>
      `;

      mNode.addEventListener('click', () => {
        const card = document.getElementById('card-master');
        if (card) {
          card.scrollIntoView({ behavior: 'smooth', block: 'center' });
          card.style.borderColor = modInfo.color;
          card.style.boxShadow = `0 0 40px ${modInfo.color}`;
          setTimeout(() => {
            card.style.borderColor = '';
            card.style.boxShadow = `0 16px 32px rgba(0, 0, 0, 0.6), inset 0 1px 0 rgba(255, 255, 255, 0.1), 0 0 15px ${modInfo.color}1e`;
          }, 1200);
        }
      });

      mNode.addEventListener('mouseenter', () => {
        const card = document.getElementById('card-master');
        if (card) {
          card.style.borderColor = modInfo.color;
          card.style.boxShadow = `0 0 30px ${modInfo.color}66`;
        }
      });
      mNode.addEventListener('mouseleave', () => {
        const card = document.getElementById('card-master');
        if (card) {
          card.style.borderColor = '';
          card.style.boxShadow = `0 16px 32px rgba(0, 0, 0, 0.6), inset 0 1px 0 rgba(255, 255, 255, 0.1), 0 0 15px ${modInfo.color}1e`;
        }
      });

      flowChainList.appendChild(mNode);
    }

    // 4. DAC OUTPUT NODE
    const outConn = document.createElement('div');
    outConn.className = 'flow-arrow-connector static-node';
    outConn.textContent = '▼ ▼ ▼';
    flowChainList.appendChild(outConn);

    const outNode = document.createElement('div');
    outNode.className = 'flow-node-item static-node';
    outNode.style.borderLeft = '3px solid var(--sf-green)';
    outNode.innerHTML = `
      <div class="flow-node-left">
        <span class="flow-node-idx">OUT</span>
        <span class="flow-node-name" style="color: var(--sf-green);">DAC OUTPUT</span>
      </div>
      <span class="flow-node-tag" style="background: rgba(120,149,130,0.15); color: var(--sf-green); border: 1px solid rgba(120,149,130,0.3);">MAIN</span>
    `;
    flowChainList.appendChild(outNode);
    saveCurrentSessionState();
  }

  updateSignalFlowSideRack();





  document.querySelectorAll('.sortable-slot').forEach(slot => {
    const removeBtn = slot.querySelector('.card-remove-btn');
    const cardId = slot.dataset.cardId;

    if (removeBtn) {
      removeBtn.addEventListener('click', () => {
        if (cardId === 'master') return;
        slot.style.display = 'none';
        setCardBypassed(cardId, true, true, false);
        updateDockTabVisibility(cardId);
        saveAndSyncOrder();
      });
    }

    updateDockTabVisibility(cardId);
  });

  // ---- 10. REALTIME VST AUDIO TELEMETRY & PHYSICS RENDERERS ----------------
  let frameCount = 0;

  function drawHudGrid(ctx, w, h, strokeStyle = 'rgba(201, 130, 79, 0.08)') {
    ctx.strokeStyle = strokeStyle;
    ctx.lineWidth = 1;
    for (let x = 0; x < w; x += 30) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke(); }
    for (let y = 0; y < h; y += 30) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke(); }
  }

  // 1. BUS COMPRESSOR (REALTIME AUDIO GAIN REDUCTION TELEMETRY)
  const compVuCanvas = document.getElementById('compVuCanvas');
  const compVuCtx = compVuCanvas ? compVuCanvas.getContext('2d') : null;
  let grNeedleDbCurrent = 0;

  function renderCompVuMeter() {
    if (!compVuCtx) return;
    if (cardBypassState['comp']) {
      grNeedleDbCurrent = 0;
      compVuCtx.clearRect(0, 0, compVuCanvas.width, compVuCanvas.height);
      return;
    }
    const w = compVuCanvas.width, h = compVuCanvas.height;
    const cx = w / 2, cy = 170, rOuter = 132;
    compVuCtx.clearRect(0, 0, w, h);

    // 1. VINTAGE INCANDESCENT BACKLIT DIAL FACE (WARM PARCHMENT-AMBER DIAL)
    const bgGrad = compVuCtx.createRadialGradient(cx, 20, 10, cx, cy - 20, 140);
    bgGrad.addColorStop(0, '#2b2114');
    bgGrad.addColorStop(0.4, '#1b140b');
    bgGrad.addColorStop(0.85, '#0f0a05');
    bgGrad.addColorStop(1, '#050302');
    compVuCtx.fillStyle = bgGrad;
    compVuCtx.fillRect(0, 0, w, h);

    // Warm top bulb glow aura
    const lampGlow = compVuCtx.createRadialGradient(cx, 0, 5, cx, 0, 100);
    lampGlow.addColorStop(0, 'rgba(255, 185, 45, 0.45)');
    lampGlow.addColorStop(0.55, 'rgba(255, 140, 20, 0.16)');
    lampGlow.addColorStop(1, 'transparent');
    compVuCtx.fillStyle = lampGlow;
    compVuCtx.fillRect(0, 0, w, h);

    const startAngle = -Math.PI * 0.68;
    const endAngle = -Math.PI * 0.32;
    const totalAngle = endAngle - startAngle;

    const compThresh = getParamVal('compThresh', 0);
    const compRatio = getParamVal('compRatio', 3);

    const typeBtn = document.querySelector('[data-grp="compType"].active');
    const compType = typeBtn ? typeBtn.textContent.trim() : 'API VCA';

    const attackBtn = document.querySelector('[data-grp="compAttack"].active');
    const compAttackMs = attackBtn ? attackBtn.textContent.trim() : '1';

    // 2. LOGO & BRANDING — PLACED CLEANLY AT TOP LEFT (ZERO OVERLAP WITH ARC)
    compVuCtx.font = '900 12px "Archivo", sans-serif';
    compVuCtx.fillStyle = '#ffbe3b';
    compVuCtx.textAlign = 'left';
    compVuCtx.shadowColor = 'rgba(255, 190, 59, 0.5)';
    compVuCtx.shadowBlur = 4;
    compVuCtx.fillText('VU', 16, 20);
    compVuCtx.shadowBlur = 0;

    compVuCtx.font = '700 7.5px "Archivo", sans-serif';
    compVuCtx.fillStyle = 'rgba(255, 190, 59, 0.75)';
    compVuCtx.fillText('GAIN REDUCTION dB', 16, 31);

    // Top Right Status Telemetry Badge
    compVuCtx.font = '700 8.5px "Archivo", sans-serif';
    compVuCtx.fillStyle = '#b29b69';
    compVuCtx.textAlign = 'right';
    const ratioLabel = compRatio >= 20 ? 'LIM' : `${compRatio.toFixed(compRatio % 1 ? 1 : 0)}:1`;
    compVuCtx.fillText(`${compType} • ${compAttackMs}ms • ${ratioLabel}`, w - 16, 20);

    // 3. MAIN GAIN-REDUCTION SCALE ARC
    compVuCtx.beginPath();
    compVuCtx.arc(cx, cy, rOuter, startAngle, endAngle);
    compVuCtx.strokeStyle = '#b29b69';
    compVuCtx.lineWidth = 2.2;
    compVuCtx.stroke();

    // These points define both the printed scale and the needle transform.
    // A GR meter cannot report positive dB, so 0 dB is the right endpoint.
    const grScalePoints = [
      { db: -20, val: '20', pct: 0.05 },
      { db: -10, val: '10', pct: 0.22 },
      { db: -7,  val: '7',  pct: 0.35 },
      { db: -5,  val: '5',  pct: 0.47 },
      { db: -3,  val: '3',  pct: 0.60 },
      { db: -2,  val: '2',  pct: 0.69 },
      { db: -1,  val: '1',  pct: 0.80 },
      { db: 0,   val: '0',  pct: 0.95 }
    ];

    compVuCtx.font = '700 8.5px "Archivo", sans-serif';
    compVuCtx.textAlign = 'center';

    grScalePoints.forEach(t => {
      const ang = startAngle + totalAngle * t.pct;
      const cosA = Math.cos(ang), sinA = Math.sin(ang);
      const tickLen = 8;

      compVuCtx.beginPath();
      compVuCtx.moveTo(cx + cosA * (rOuter - 1), cy + sinA * (rOuter - 1));
      compVuCtx.lineTo(cx + cosA * (rOuter + tickLen), cy + sinA * (rOuter + tickLen));
      compVuCtx.strokeStyle = '#b29b69';
      compVuCtx.lineWidth = 2.0;
      compVuCtx.stroke();

      const lblR = rOuter - 15;
      compVuCtx.fillStyle = '#fff0b3';
      compVuCtx.fillText(t.val, cx + cosA * lblR, cy + sinA * lblR + 3);
    });

    // 5. BALLISTICS & NEEDLE COMPUTATION
    const isLive = getIsLiveAudioActive();
    let targetGrDb = 0;

    if (isLive) {
      targetGrDb = window.realtimeAudioMeters.compGr;
    }

    targetGrDb = Math.max(-20, Math.min(0, Number(targetGrDb) || 0));
    const needleCoefficient = targetGrDb < grNeedleDbCurrent ? 0.42 : 0.12;
    grNeedleDbCurrent += (targetGrDb - grNeedleDbCurrent) * needleCoefficient;

    function reductionDbToScalePct(reductionDb) {
      const clamped = Math.max(-20, Math.min(0, reductionDb));
      for (let i = 0; i < grScalePoints.length - 1; ++i) {
        const left = grScalePoints[i];
        const right = grScalePoints[i + 1];
        if (clamped <= right.db) {
          const fraction = (clamped - left.db) / (right.db - left.db);
          return left.pct + fraction * (right.pct - left.pct);
        }
      }
      return grScalePoints[grScalePoints.length - 1].pct;
    }

    const needlePct = reductionDbToScalePct(grNeedleDbCurrent);
    const needleAngle = startAngle + totalAngle * needlePct;

    // 6. 3D NEEDLE DROP-SHADOW
    compVuCtx.save();
    compVuCtx.translate(cx + 3, cy + 3);
    compVuCtx.rotate(needleAngle + Math.PI / 2);

    compVuCtx.beginPath();
    compVuCtx.moveTo(0, 12);
    compVuCtx.lineTo(-2, -rOuter + 6);
    compVuCtx.lineTo(0, -rOuter - 6);
    compVuCtx.lineTo(2, -rOuter + 6);
    compVuCtx.closePath();
    compVuCtx.fillStyle = 'rgba(0, 0, 0, 0.5)';
    compVuCtx.fill();
    compVuCtx.restore();

    // 7. REALISTIC TAPERED 3D NEEDLE POINTER
    compVuCtx.save();
    compVuCtx.translate(cx, cy);
    compVuCtx.rotate(needleAngle + Math.PI / 2);

    compVuCtx.beginPath();
    compVuCtx.moveTo(-2.2, 12);
    compVuCtx.lineTo(-0.8, -rOuter + 8);
    compVuCtx.lineTo(0, -rOuter - 6);
    compVuCtx.lineTo(0.8, -rOuter + 8);
    compVuCtx.lineTo(2.2, 12);
    compVuCtx.closePath();

    const needleGrad = compVuCtx.createLinearGradient(0, 12, 0, -rOuter);
    needleGrad.addColorStop(0, '#c99362');
    needleGrad.addColorStop(0.7, '#b29b69');
    needleGrad.addColorStop(1, '#bf6d70');
    compVuCtx.fillStyle = needleGrad;
    compVuCtx.shadowColor = '#b29b69';
    compVuCtx.shadowBlur = 6;
    compVuCtx.fill();
    compVuCtx.shadowBlur = 0;

    // 8. 3D METALLIC PIVOT HUB / CAP
    compVuCtx.beginPath();
    compVuCtx.arc(0, 0, 9, 0, Math.PI * 2);
    compVuCtx.fillStyle = '#0f1218';
    compVuCtx.fill();
    compVuCtx.strokeStyle = '#b29b69';
    compVuCtx.lineWidth = 1.5;
    compVuCtx.stroke();

    compVuCtx.beginPath();
    compVuCtx.arc(0, 0, 4.5, 0, Math.PI * 2);
    compVuCtx.fillStyle = '#e0a96d';
    compVuCtx.fill();

    compVuCtx.restore();

    // Glass Cover Glare Sheen
    const glassGrad = compVuCtx.createLinearGradient(0, 0, w, h);
    glassGrad.addColorStop(0, 'rgba(255, 255, 255, 0.08)');
    glassGrad.addColorStop(0.35, 'transparent');
    glassGrad.addColorStop(1, 'rgba(255, 255, 255, 0.03)');
    compVuCtx.fillStyle = glassGrad;
    compVuCtx.fillRect(0, 0, w, h);
  }

  // 2. BRICKWALL LIMITER (REALTIME AUDIO CEILING & PEAK GAIN REDUCTION TELEMETRY)
  const limiterCanvas = document.getElementById('limiterCanvas');
  const limiterCtx = limiterCanvas ? limiterCanvas.getContext('2d') : null;
  const limiterWaveHistory = [];
  const maxHistoryPoints = 140;

  function renderLimiter() {
    if (!limiterCtx || cardBypassState['limiter']) return;
    const w = limiterCanvas.width, h = limiterCanvas.height;
    limiterCtx.clearRect(0, 0, w, h);
    drawHudGrid(limiterCtx, w, h, 'rgba(191, 109, 112, 0.08)');

    const limCeiling = getParamVal('limCeiling', -0.3);
    const limRelease = getParamVal('limRelease', 120);
    const limGain = getParamVal('limGain', 6);
    const arcBtn = document.querySelector('[data-grp="limArc"].active');
    const arcMode = arcBtn ? arcBtn.textContent : 'ARC AUTO';

    const ispBtn = document.querySelector('[data-grp="limIsp"].active');
    const isIspActive = !!ispBtn;

    const ceilingY = 25 + ((0 - limCeiling) / 6) * 30;
    const isLive = getIsLiveAudioActive();

    let rawInputPeakDb = -100;
    let grDb = 0;

    if (isLive) {
      const peakLinear = Math.max(0.0001, window.realtimeAudioMeters.peakL);
      rawInputPeakDb = 20 * Math.log10(peakLinear);
      grDb = window.realtimeAudioMeters.limGr;
    }

    const outputDb = Math.min(limCeiling, rawInputPeakDb);

    limiterWaveHistory.push({ inputDb: rawInputPeakDb, outputDb: outputDb, grDb: grDb });
    if (limiterWaveHistory.length > maxHistoryPoints) limiterWaveHistory.shift();

    // Top Telemetry Header Banner
    limiterCtx.font = '700 8px "Archivo", sans-serif';
    limiterCtx.fillStyle = '#bf6d70';
    limiterCtx.textAlign = 'left';
    limiterCtx.fillText(`DRIVE +${limGain.toFixed(1)}dB  •  CEIL ${limCeiling.toFixed(1)}dB  •  ${arcMode}`, 10, 14);

    // Ceiling Dashed Line
    limiterCtx.save();
    limiterCtx.setLineDash([4, 4]);
    limiterCtx.beginPath();
    limiterCtx.moveTo(0, ceilingY);
    limiterCtx.lineTo(w, ceilingY);
    limiterCtx.strokeStyle = 'rgba(191, 109, 112, 0.85)';
    limiterCtx.lineWidth = 1.5;
    limiterCtx.stroke();
    limiterCtx.restore();

    // Waveform Trace
    const dx = w / maxHistoryPoints;
    limiterCtx.beginPath();
    limiterCtx.strokeStyle = '#c9824f';
    limiterCtx.lineWidth = 2;

    limiterWaveHistory.forEach((pt, i) => {
      const x = i * dx;
      const waveY = h * 0.65 - pt.outputDb * 2.5;
      if (i === 0) limiterCtx.moveTo(x, waveY);
      else limiterCtx.lineTo(x, waveY);
    });
    limiterCtx.stroke();

    // Gain Reduction Pulses
    limiterCtx.beginPath();
    limiterCtx.strokeStyle = '#bf6d70';
    limiterCtx.lineWidth = 2.2;

    let inClippingZone = false;
    limiterWaveHistory.forEach((pt, i) => {
      const x = i * dx;
      if (pt.grDb < -0.05) {
        const grY = ceilingY + Math.abs(pt.grDb) * 3;
        if (!inClippingZone) {
          limiterCtx.moveTo(x, ceilingY);
          inClippingZone = true;
        }
        limiterCtx.lineTo(x, grY);
      } else {
        if (inClippingZone) {
          limiterCtx.lineTo(x, ceilingY);
          inClippingZone = false;
        }
      }
    });
    limiterCtx.stroke();
  }

  // 3. ANALOG TAPE DELAY (INTERACTIVE: TIME, FEEDBACK, MIX)
  const tapeCanvas = document.getElementById('tapeMachineCanvas');
  const tapeCtx = tapeCanvas ? tapeCanvas.getContext('2d') : null;
  let tapeAngle = 0;

  function renderTapeMachine() {
    if (!tapeCtx || cardBypassState['delay']) return;
    const w = tapeCanvas.width, h = tapeCanvas.height;
    tapeCtx.clearRect(0, 0, w, h);
    drawHudGrid(tapeCtx, w, h, 'rgba(201, 147, 98, 0.08)');

    const delayTime = getParamVal('delayTime', 375);
    const delayFeedback = getParamVal('delayFeedback', 45);
    const delayTone = getParamVal('delayTone', 6500);
    const delayMix = getParamVal('delayMix', 25);

    const activeSyncBtn = document.querySelector('[data-grp="delaySync"].active');
    const syncMode = activeSyncBtn ? activeSyncBtn.textContent : 'STEREO TAPE';

    const speedFactor = 0.01 + (1010 - delayTime) / 1000 * 0.08;
    tapeAngle += speedFactor;

    // Header Status Text
    tapeCtx.font = '700 7.5px "Archivo", sans-serif';
    tapeCtx.fillStyle = '#b29b69';
    tapeCtx.textAlign = 'left';
    tapeCtx.fillText(`${syncMode} • ${delayTime.toFixed(0)}ms • TONE ${(delayTone/1000).toFixed(1)}kHz`, 10, 14);

    if (delayFeedback > 100) {
      tapeCtx.fillStyle = '#bf6d70';
      tapeCtx.textAlign = 'right';
      tapeCtx.fillText('⚠️ SELF-OSCILLATION', w - 10, 14);
    }

    const leftCx = 65, rightCx = 275, reelCy = 52;
    const reelOuterR = 32;

    tapeCtx.beginPath();
    tapeCtx.moveTo(leftCx, reelCy + reelOuterR - 2);
    tapeCtx.lineTo(100, 90);
    tapeCtx.lineTo(240, 90);
    tapeCtx.lineTo(rightCx, reelCy + reelOuterR - 2);
    tapeCtx.strokeStyle = '#2b1b12';
    tapeCtx.lineWidth = 3.5;
    tapeCtx.stroke();

    const pulsePos = (frameCount * 3 * speedFactor * 10) % 140 + 100;
    const trailLen = (delayFeedback / 95) * 40;

    tapeCtx.beginPath();
    tapeCtx.moveTo(pulsePos - trailLen, 90);
    tapeCtx.lineTo(pulsePos, 90);
    tapeCtx.strokeStyle = `rgba(201, 147, 98, ${(delayMix / 100).toFixed(2)})`;
    tapeCtx.lineWidth = 3;
    tapeCtx.stroke();

    tapeCtx.beginPath();
    tapeCtx.arc(pulsePos, 90, 3.5, 0, Math.PI * 2);
    tapeCtx.fillStyle = '#c99362';
    tapeCtx.shadowColor = '#c99362';
    tapeCtx.shadowBlur = 8;
    tapeCtx.fill();
    tapeCtx.shadowBlur = 0;

    function drawTapeReel(cx, cy, radius, angle, tapePackRatio) {
      tapeCtx.beginPath();
      tapeCtx.arc(cx, cy, radius * tapePackRatio, 0, Math.PI * 2);
      tapeCtx.fillStyle = '#1c120c';
      tapeCtx.fill();

      tapeCtx.beginPath();
      tapeCtx.arc(cx, cy, radius, 0, Math.PI * 2);
      tapeCtx.strokeStyle = '#5a6982';
      tapeCtx.lineWidth = 2;
      tapeCtx.stroke();

      tapeCtx.save();
      tapeCtx.translate(cx, cy);
      tapeCtx.rotate(angle);

      for (let s = 0; s < 3; s++) {
        tapeCtx.save();
        tapeCtx.rotate((s * Math.PI * 2) / 3);

        tapeCtx.beginPath();
        tapeCtx.arc(0, 0, radius - 4, -Math.PI / 6, Math.PI / 6);
        tapeCtx.arc(0, 0, 10, Math.PI / 6, -Math.PI / 6, true);
        tapeCtx.closePath();
        tapeCtx.fillStyle = 'rgba(7, 11, 18, 0.85)';
        tapeCtx.fill();
        tapeCtx.strokeStyle = 'rgba(255, 255, 255, 0.2)';
        tapeCtx.lineWidth = 1;
        tapeCtx.stroke();
        tapeCtx.restore();
      }

      tapeCtx.beginPath();
      tapeCtx.arc(0, 0, 7, 0, Math.PI * 2);
      tapeCtx.fillStyle = '#3a485e';
      tapeCtx.fill();
      tapeCtx.restore();
    }

    const packLeft = 0.88 - (delayFeedback / 100) * 0.3;
    const packRight = 0.45 + (delayFeedback / 100) * 0.3;
    drawTapeReel(leftCx, reelCy, reelOuterR, tapeAngle, packLeft);
    drawTapeReel(rightCx, reelCy, reelOuterR, -tapeAngle, packRight);

    const heads = [
      { x: 120, label: 'ERASE', color: '#bf6d70' },
      { x: 155, label: 'REC', color: '#c99362' },
      { x: 190, label: 'PLAY 1', color: '#c9824f' },
      { x: 220, label: 'PLAY 2', color: '#c9824f' }
    ];

    heads.forEach((hd, idx) => {
      tapeCtx.fillStyle = '#202b3c';
      tapeCtx.fillRect(hd.x - 8, 80, 16, 18);
      tapeCtx.strokeStyle = 'rgba(255, 255, 255, 0.3)';
      tapeCtx.lineWidth = 1;
      tapeCtx.strokeRect(hd.x - 8, 80, 16, 18);

      const isActive = (frameCount + idx * 8) % 18 < (delayMix / 5);
      tapeCtx.beginPath();
      tapeCtx.arc(hd.x, 94, 2, 0, Math.PI * 2);
      tapeCtx.fillStyle = isActive ? hd.color : '#151d2a';
      if (isActive) {
        tapeCtx.shadowColor = hd.color;
        tapeCtx.shadowBlur = 6;
      }
      tapeCtx.fill();
      tapeCtx.shadowBlur = 0;
    });
  }

  // 4. GUITAR AMP (INTERACTIVE: DRIVE GAIN, BASS, TREBLE)
  const ampCanvas = document.getElementById('ampCanvas');
  const ampCtx = ampCanvas ? ampCanvas.getContext('2d') : null;

  function renderAmp() {
    if (!ampCtx || cardBypassState['amp']) return;
    const w = ampCanvas.width, h = ampCanvas.height;
    ampCtx.clearRect(0, 0, w, h);
    drawHudGrid(ampCtx, w, h, 'rgba(120, 149, 130, 0.08)');

    const driveGain = getParamVal('ampGainK', 12);
    const bass = getParamVal('ampBass', 1.5);
    const mid = getParamVal('ampMid', 0);
    const treble = getParamVal('ampTreble', 2.8);

    const activeChanBtn = document.querySelector('[data-grp="ampChan"].active');
    const chanMode = activeChanBtn ? activeChanBtn.textContent : 'BRIT PLEXI';

    let glowColor = '#c99362';
    let ionColor = 'rgba(130, 121, 143, 0.32)';
    if (chanMode.includes('CLEAN')) {
      glowColor = '#789582'; ionColor = 'rgba(201, 130, 79, 0.2)';
    } else if (chanMode.includes('RECTO')) {
      glowColor = '#bf6d70'; ionColor = 'rgba(191, 109, 112, 0.45)';
    }

    const isLive = getIsLiveAudioActive();
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;
    const tubeDrivePulse = (0.25 + (driveGain / 30) * 0.75) * (isLive ? Math.max(0.2, livePeak * 1.4) : 1.0);

    // 1. TOP TELEMETRY STATUS BANNER
    ampCtx.font = '700 8px "Archivo", sans-serif';
    ampCtx.fillStyle = '#789582';
    ampCtx.textAlign = 'left';
    ampCtx.fillText(`${chanMode}  •  12AX7 + EL34 STACK  •  DRIVE +${driveGain.toFixed(1)}dB`, 10, 14);

    // 2. PREAMP & POWER VACUUM TUBES (4 TUBE ARRAY)
    const tubes = [
      { x: 30,  type: '12AX7', r: 10, h: 50 },
      { x: 58,  type: '12AX7', r: 10, h: 50 },
      { x: 92,  type: 'EL34',  r: 14, h: 64 },
      { x: 130, type: 'EL34',  r: 14, h: 64 }
    ];

    tubes.forEach(t => {
      const topY = 22 + (64 - t.h);
      const botY = topY + t.h;

      // Tube Metallic Base Socket
      ampCtx.fillStyle = '#151c28';
      ampCtx.fillRect(t.x - t.r - 2, botY - 6, (t.r + 2) * 2, 9);
      ampCtx.strokeStyle = '#334155';
      ampCtx.lineWidth = 1;
      ampCtx.strokeRect(t.x - t.r - 2, botY - 6, (t.r + 2) * 2, 9);

      // Anode Plate Core Inside Tube
      ampCtx.fillStyle = '#2d3748';
      ampCtx.fillRect(t.x - t.r + 3, topY + 12, (t.r - 3) * 2, t.h - 22);

      // Plasma Ionization Cloud Glow
      const plasmaGrad = ampCtx.createRadialGradient(t.x, topY + t.h * 0.5, 2, t.x, topY + t.h * 0.5, t.r * 1.7);
      plasmaGrad.addColorStop(0, ionColor);
      plasmaGrad.addColorStop(1, 'transparent');
      ampCtx.fillStyle = plasmaGrad;
      ampCtx.beginPath();
      ampCtx.arc(t.x, topY + t.h * 0.5, t.r * 1.7, 0, Math.PI * 2);
      ampCtx.fill();

      // Tungsten Filament Glow Core
      const glowR = Math.max(2, (t.r * 0.75) * tubeDrivePulse);
      const heaterGrad = ampCtx.createRadialGradient(t.x, topY + t.h * 0.55, 1, t.x, topY + t.h * 0.55, glowR * 1.6);
      heaterGrad.addColorStop(0, '#ffffff');
      heaterGrad.addColorStop(0.35, glowColor);
      heaterGrad.addColorStop(1, 'transparent');

      ampCtx.beginPath();
      ampCtx.arc(t.x, topY + t.h * 0.55, glowR * 1.6, 0, Math.PI * 2);
      ampCtx.fillStyle = heaterGrad;
      ampCtx.shadowColor = glowColor;
      ampCtx.shadowBlur = Math.max(2, 10 * tubeDrivePulse);
      ampCtx.fill();
      ampCtx.shadowBlur = 0;

      // 3D Glass Dome Envelope Outline & Specular Glare
      ampCtx.beginPath();
      ampCtx.arc(t.x, topY + t.r, t.r, Math.PI, 0);
      ampCtx.lineTo(t.x + t.r, botY);
      ampCtx.lineTo(t.x - t.r, botY);
      ampCtx.closePath();
      ampCtx.strokeStyle = 'rgba(255, 255, 255, 0.45)';
      ampCtx.lineWidth = 1.2;
      ampCtx.stroke();

      // Specular Glass Reflection
      ampCtx.beginPath();
      ampCtx.moveTo(t.x - t.r + 3, topY + 8);
      ampCtx.lineTo(t.x - t.r + 3, botY - 8);
      ampCtx.strokeStyle = 'rgba(255, 255, 255, 0.35)';
      ampCtx.lineWidth = 1;
      ampCtx.stroke();
    });

    // 3. CENTER INTERACTIVE TUBE CLIPPING OSCILLOSCOPE (x: 155 to 245)
    const scopeX = 155, scopeW = 85, scopeCy = h / 2 + 6;
    ampCtx.strokeStyle = 'rgba(120, 149, 130, 0.15)';
    ampCtx.lineWidth = 1;
    ampCtx.strokeRect(scopeX, 22, scopeW, h - 28);

    ampCtx.beginPath();
    ampCtx.strokeStyle = '#789582';
    ampCtx.lineWidth = 2;
    ampCtx.shadowColor = '#789582';
    ampCtx.shadowBlur = 6;

    const freqFactor = 3 + (treble + 12) * 0.15;
    for (let x = 0; x < scopeW; x += 2) {
      const inWave = Math.sin((x / scopeW) * Math.PI * freqFactor + frameCount * 0.12) * (0.6 + (driveGain / 30) * 1.8) * (isLive ? livePeak : 1);
      const saturated = Math.tanh(inWave * 1.4) * (h * 0.32);
      const drawX = scopeX + x;
      const drawY = scopeCy - saturated;

      if (x === 0) ampCtx.moveTo(drawX, drawY);
      else ampCtx.lineTo(drawX, drawY);
    }
    ampCtx.stroke();
    ampCtx.shadowBlur = 0;

    // 4. CELESTION 4x12 SPEAKER CABINET (x: 290)
    const cabCx = 290, cabCy = h / 2 + 6, cabR = 34;
    const coneFlex = (isLive ? (livePeak * 14) : Math.sin(frameCount * 0.14) * 2.5) * (1 + (bass + 12) * 0.08);
    const dynamicConeR = Math.max(10, cabR + coneFlex);

    // Speaker Cone Base
    const coneGrad = ampCtx.createRadialGradient(cabCx, cabCy, 4, cabCx, cabCy, dynamicConeR);
    coneGrad.addColorStop(0, '#2d3748');
    coneGrad.addColorStop(0.5, '#1a202c');
    coneGrad.addColorStop(0.9, '#0d1117');
    coneGrad.addColorStop(1, '#000000');

    ampCtx.beginPath();
    ampCtx.arc(cabCx, cabCy, dynamicConeR, 0, Math.PI * 2);
    ampCtx.fillStyle = coneGrad;
    ampCtx.fill();
    ampCtx.strokeStyle = 'rgba(120, 149, 130, 0.4)';
    ampCtx.lineWidth = 1.2;
    ampCtx.stroke();

    // Concentric Paper Rib Rings
    [0.75, 0.5, 0.32].forEach(ratio => {
      ampCtx.beginPath();
      ampCtx.arc(cabCx, cabCy, dynamicConeR * ratio, 0, Math.PI * 2);
      ampCtx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
      ampCtx.lineWidth = 1;
      ampCtx.stroke();
    });

    // Chrome Center Dust Cap
    ampCtx.beginPath();
    ampCtx.arc(cabCx - 2, cabCy - 2, 9, 0, Math.PI * 2);
    const capGrad = ampCtx.createRadialGradient(cabCx - 2, cabCy - 2, 1, cabCx, cabCy, 10);
    capGrad.addColorStop(0, '#ffffff');
    capGrad.addColorStop(0.4, '#718096');
    capGrad.addColorStop(1, '#2d3748');
    ampCtx.fillStyle = capGrad;
    ampCtx.fill();
  }

  // 5. VALVE SATURATION (INTERACTIVE: SATURATION GAIN, TONE)
  const driveCanvas = document.getElementById('driveCanvas');
  const driveCtx = driveCanvas ? driveCanvas.getContext('2d') : null;

  function renderDriveGraph() {
    if (!driveCtx || cardBypassState['drive']) return;
    const w = driveCanvas.width, h = driveCanvas.height;
    driveCtx.clearRect(0, 0, w, h);
    drawHudGrid(driveCtx, w, h, 'rgba(201, 147, 98, 0.08)');

    const driveVal = getParamVal('driveGain', 12);
    const toneVal = getParamVal('driveTone', 1.2);
    const driveMix = getParamVal('driveMix', 100);
    const activeModeBtn = document.querySelector('[data-grp="driveMode"].active');
    const driveMode = activeModeBtn ? activeModeBtn.textContent : 'TRIODE 2ND';

    const isLive = getIsLiveAudioActive();
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;

    // Top Header Status Banner
    driveCtx.font = '700 8px "Archivo", sans-serif';
    driveCtx.fillStyle = '#b29b69';
    driveCtx.textAlign = 'left';
    driveCtx.fillText(`${driveMode}  •  DRIVE +${driveVal.toFixed(1)}dB  •  MIX ${driveMix.toFixed(0)}%`, 10, 14);

    // 1. 3D IRON CORE TRANSFORMER & VALVE TRIODE (x: 10 to 110)
    const txCx = 38, txCy = h / 2 + 5;
    // Metallic Transformer E-I Core Plates
    driveCtx.fillStyle = '#1e293b';
    driveCtx.fillRect(txCx - 22, txCy - 28, 44, 56);
    driveCtx.strokeStyle = '#475569';
    driveCtx.lineWidth = 1.5;
    driveCtx.strokeRect(txCx - 22, txCy - 28, 44, 56);

    // Copper Wire Windings
    driveCtx.fillStyle = '#b45309';
    driveCtx.fillRect(txCx - 14, txCy - 20, 28, 40);
    driveCtx.strokeStyle = '#f59e0b';
    driveCtx.lineWidth = 1;
    for (let y = txCy - 18; y < txCy + 20; y += 4) {
      driveCtx.beginPath();
      driveCtx.moveTo(txCx - 14, y);
      driveCtx.lineTo(txCx + 14, y);
      driveCtx.stroke();
    }

    // Vacuum Triode Tube (x = 88)
    const tubeCx = 88, tubeCy = h / 2 + 5;
    const glowR = (8 + (driveVal / 24) * 16) * (isLive ? Math.max(0.2, livePeak * 1.4) : 1);

    const tubeGrad = driveCtx.createRadialGradient(tubeCx, tubeCy, 2, tubeCx, tubeCy, Math.max(2, glowR));
    tubeGrad.addColorStop(0, '#ffffff');
    tubeGrad.addColorStop(0.35, '#c99362');
    tubeGrad.addColorStop(0.75, 'rgba(191, 109, 112, 0.45)');
    tubeGrad.addColorStop(1, 'transparent');

    driveCtx.beginPath();
    driveCtx.arc(tubeCx, tubeCy, Math.max(2, glowR), 0, Math.PI * 2);
    driveCtx.fillStyle = tubeGrad;
    driveCtx.shadowColor = '#c99362';
    driveCtx.shadowBlur = 10 * (driveVal / 24);
    driveCtx.fill();
    driveCtx.shadowBlur = 0;

    driveCtx.beginPath();
    driveCtx.arc(tubeCx, tubeCy - 12, 10, Math.PI, 0);
    driveCtx.lineTo(tubeCx + 10, tubeCy + 22);
    driveCtx.lineTo(tubeCx - 10, tubeCy + 22);
    driveCtx.closePath();
    driveCtx.strokeStyle = 'rgba(255, 255, 255, 0.4)';
    driveCtx.lineWidth = 1.2;
    driveCtx.stroke();

    // 2. INTERACTIVE HARMONIC TRANSFER CURVE OSCILLOSCOPE (x: 120 to 330)
    const scopeX = 120, scopeW = 210, scopeCy = h / 2 + 5;
    driveCtx.strokeStyle = 'rgba(201, 147, 98, 0.15)';
    driveCtx.lineWidth = 1;
    driveCtx.strokeRect(scopeX, 22, scopeW, h - 28);

    driveCtx.beginPath();
    driveCtx.strokeStyle = '#c99362';
    driveCtx.lineWidth = 2.2;
    driveCtx.shadowColor = '#c99362';
    driveCtx.shadowBlur = 6;

    for (let x = 0; x < scopeW; x += 2) {
      const rawInput = Math.sin((x / scopeW) * Math.PI * 4 + frameCount * 0.1) * (0.6 + (driveVal / 24) * 1.8) * (isLive ? livePeak : 1);
      const toneOffset = (toneVal / 6) * 4;
      const isPentode = driveMode.includes('PENTODE');
      const isIron = driveMode.includes('IRON');

      let saturated = 0;
      if (isPentode) {
        // Pure 3rd order odd harmonic tanh saturation
        saturated = Math.tanh(rawInput * 1.5) * (h * 0.32);
      } else if (isIron) {
        // Transformer core low pre-emphasis + combined 2nd/3rd harmonics
        saturated = (Math.tanh(rawInput) + 0.12 * rawInput * rawInput) * (h * 0.28);
      } else {
        // Triode 2nd order even harmonic asymmetric saturation
        saturated = (Math.tanh(rawInput) + 0.08 * rawInput * rawInput + (toneOffset * 0.05)) * (h * 0.3);
      }

      const drawX = scopeX + x;
      const drawY = scopeCy - saturated;

      if (x === 0) driveCtx.moveTo(drawX, drawY);
      else driveCtx.lineTo(drawX, drawY);
    }
    driveCtx.stroke();
    driveCtx.shadowBlur = 0;
  }

  // 6. RESTORED CLASSIC 3D PLATE REVERB ANIMATION WITH SPRINGS & RIPPLES (INTERACTIVE: DECAY, SIZE, MIX)
  const revCanvas = document.getElementById('reverbCanvas');
  const revCtx = revCanvas ? revCanvas.getContext('2d') : null;

  function renderReverb3DSpace() {
    if (!revCtx || cardBypassState['reverb']) return;
    const w = revCanvas.width, h = revCanvas.height;
    const cx = w / 2, cy = h / 2 + 5;
    revCtx.clearRect(0, 0, w, h);
    drawHudGrid(revCtx, w, h, 'rgba(120, 149, 130, 0.08)');

    const decayVal = getParamVal('revDecay', 3.5);
    const sizeVal = getParamVal('revSize', 65);
    const preDelayVal = getParamVal('revPreDelay', 25);
    const dampVal = getParamVal('revDamp', 40);
    const mixVal = getParamVal('revMix', 30);

    const activeModeBtn = document.querySelector('[data-grp="revMode"].active');
    const revMode = activeModeBtn ? activeModeBtn.textContent : 'EMT 140 BRIGHT';

    // Top Header Status Banner
    revCtx.font = '700 8px "Archivo", sans-serif';
    revCtx.fillStyle = '#789582';
    revCtx.textAlign = 'left';
    revCtx.fillText(`${revMode}  •  DECAY ${decayVal.toFixed(1)}s  •  SIZE ${sizeVal.toFixed(0)}%  •  PRE ${preDelayVal.toFixed(0)}ms`, 10, 14);

    const plateW = 140 + (sizeVal / 100) * 130;
    const plateH = 40 + (sizeVal / 100) * 32;
    const px = cx - plateW / 2;
    const py = cy - plateH / 2;

    // EMT 140 Steel Outer Suspension Frame
    revCtx.strokeStyle = '#334155';
    revCtx.lineWidth = 2;
    revCtx.strokeRect(px - 10, py - 6, plateW + 20, plateH + 12);

    // Cold-Rolled Steel Plate Surface
    const plateGrad = revCtx.createLinearGradient(px, py, px + plateW, py + plateH);
    plateGrad.addColorStop(0, '#1e293b');
    plateGrad.addColorStop(0.5, '#0f172a');
    plateGrad.addColorStop(1, '#1e293b');
    revCtx.fillStyle = plateGrad;
    revCtx.fillRect(px, py, plateW, plateH);
    revCtx.strokeStyle = 'rgba(120, 149, 130, 0.4)';
    revCtx.lineWidth = 1.2;
    revCtx.strokeRect(px, py, plateW, plateH);

    // 4 Suspension Dampening Springs with Live Tension Vibration
    const isLive = getIsLiveAudioActive();
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;
    const springVib = Math.sin(frameCount * 0.4) * (isLive ? livePeak * 3 : 1);

    const springs = [
      { x1: px - 10, y1: py - 6, x2: px + springVib, y2: py },
      { x1: px + plateW + 10, y1: py - 6, x2: px + plateW + springVib, y2: py },
      { x1: px - 10, y1: py + plateH + 6, x2: px - springVib, y2: py + plateH },
      { x1: px + plateW + 10, y1: py + plateH + 6, x2: px + plateW - springVib, y2: py + plateH }
    ];

    springs.forEach(s => {
      revCtx.beginPath();
      revCtx.moveTo(s.x1, s.y1);
      revCtx.lineTo(s.x2, s.y2);
      revCtx.strokeStyle = '#789582';
      revCtx.lineWidth = 1.5;
      revCtx.stroke();
    });

    // Central Electromagnetic Transducer Drive
    const driverX = cx, driverY = cy;
    const safeLivePeak = Math.max(0, Math.min(1, livePeak));
    const driverPulseR = isLive
      ? 5 + safeLivePeak * 5
      : 5 + Math.sin(frameCount * 0.1) * 2;
    revCtx.beginPath();
    revCtx.arc(driverX, driverY, Math.max(3, driverPulseR), 0, Math.PI * 2);
    revCtx.fillStyle = '#789582';
    revCtx.shadowColor = '#789582';
    revCtx.shadowBlur = 10 * (isLive ? Math.max(0.5, livePeak * 2) : 1);
    revCtx.fill();
    revCtx.shadowBlur = 0;

    // Stereo Pickups (Left & Right Transducers) with Signal Reception Glow
    [ { x: cx - 70, pk: 'L' }, { x: cx + 70, pk: 'R' } ].forEach(item => {
      const channelPeak = item.pk === 'L'
        ? window.realtimeAudioMeters.peakL
        : window.realtimeAudioMeters.peakR;
      const safeChannelPeak = Math.max(0, Math.min(1, channelPeak));
      const pkGlow = isLive ? 4 + safeChannelPeak * 5 : 4;
      revCtx.beginPath();
      revCtx.arc(item.x, cy, pkGlow, 0, Math.PI * 2);
      revCtx.fillStyle = '#c99362';
      revCtx.shadowColor = '#c99362';
      revCtx.shadowBlur = pkGlow * 1.5;
      revCtx.fill();
      revCtx.shadowBlur = 0;
    });

    // Dynamic Acoustic Dispersion Ripples & Boundary Reflections
    const maxR = (plateW / 2) - 8;
    const rippleSpeed = 0.8 + (decayVal / 15) * 2;
    const mixAlpha = isLive ? Math.max(0.1, livePeak) : Math.max(0.2, mixVal / 100);

    for (let r = 0; r < 5; r++) {
      const ringRadius = ((frameCount * rippleSpeed + r * 18) % maxR);
      const opacity = (1 - (ringRadius / maxR)) * mixAlpha;

      revCtx.beginPath();
      revCtx.ellipse(driverX, driverY, ringRadius, ringRadius * 0.4, 0, 0, Math.PI * 2);
      revCtx.strokeStyle = `rgba(120, 149, 130, ${(opacity * 0.85).toFixed(2)})`;
      revCtx.lineWidth = 1.5;
      revCtx.stroke();
    }
  }

  // 7. SPATIAL STEREO IMAGER (INTERACTIVE: WIDTH, PAN)
  const imgCanvas = document.getElementById('imagerCanvas');
  const imgCtx = imgCanvas ? imgCanvas.getContext('2d') : null;

  function renderImagerRadar() {
    if (!imgCtx || cardBypassState['imager']) return;
    const w = imgCanvas.width, h = imgCanvas.height;
    const cx = w / 2, cy = h / 2 + 14;
    imgCtx.clearRect(0, 0, w, h);
    drawHudGrid(imgCtx, w, h, 'rgba(201, 130, 79, 0.08)');

    const widthVal = getParamVal('imgWidth', 135);
    const panVal = getParamVal('imgPan', 0);
    const xoverVal = getParamVal('imgXover', 120);

    const activeMonoBtn = document.querySelector('[data-grp="imgBassMono"].active');
    const isBassMono = activeMonoBtn ? activeMonoBtn.textContent.includes('ON') : true;

    // Top Header Status Banner (y = 14)
    imgCtx.font = '700 8px "Archivo", sans-serif';
    imgCtx.fillStyle = '#c9824f';
    imgCtx.textAlign = 'left';
    imgCtx.fillText(`WIDTH ${widthVal.toFixed(0)}%  •  PAN ${panVal >= 0 ? '+' : ''}${panVal.toFixed(0)}%  •  BASS MONO ${isBassMono ? xoverVal.toFixed(0) + 'Hz' : 'OFF'}`, 10, 14);

    // 180-degree Goniometer Radar Field Grid
    const radarR = 40;
    imgCtx.beginPath();
    imgCtx.arc(cx, cy, radarR, Math.PI, Math.PI * 2);
    imgCtx.strokeStyle = 'rgba(201, 130, 79, 0.25)';
    imgCtx.lineWidth = 1.5;
    imgCtx.stroke();

    imgCtx.beginPath();
    imgCtx.arc(cx, cy, radarR * 0.55, Math.PI, Math.PI * 2);
    imgCtx.strokeStyle = 'rgba(201, 130, 79, 0.12)';
    imgCtx.lineWidth = 1;
    imgCtx.stroke();

    // Goniometer Axis Labels (Cleanly separated from header banner)
    imgCtx.font = '700 7px "Archivo", sans-serif';
    imgCtx.fillStyle = '#c9824f';
    imgCtx.textAlign = 'center';
    imgCtx.fillText('L', cx - radarR - 8, cy + 2);
    imgCtx.fillText('MID [0]', cx, cy - radarR - 4);
    imgCtx.fillText('R', cx + radarR + 8, cy + 2);

    const spreadX = (widthVal / 200) * 65;
    const panOffset = (panVal / 100) * 30;
    const isLive = getIsLiveAudioActive();

    // Real-Time Mid/Side Phase Vector Particles
    imgCtx.fillStyle = 'rgba(201, 130, 79, 0.85)';
    imgCtx.shadowColor = '#c9824f';
    imgCtx.shadowBlur = 4;

    const particleCount = 36;
    for (let p = 0; p < particleCount; p++) {
      const angle = (frameCount * 0.08 + p * 0.22);
      const rx = Math.sin(angle) * spreadX + panOffset;
      const ry = Math.cos(2 * angle) * 25;

      const px = cx + rx;
      const py = cy - ry - 8;

      imgCtx.beginPath();
      imgCtx.arc(px, py, 1.5, 0, Math.PI * 2);
      imgCtx.fill();
    }
    imgCtx.shadowBlur = 0;
  }

  // 8. BITCRUSHER (INTERACTIVE: BITS, REDUCE)
  const crushCanvas = document.getElementById('crusherCanvas');
  const crushCtx = crushCanvas ? crushCanvas.getContext('2d') : null;

  function renderCrusherSteps() {
    if (!crushCtx || cardBypassState['crusher']) return;
    const w = crushCanvas.width, h = crushCanvas.height;
    crushCtx.clearRect(0, 0, w, h);
    drawHudGrid(crushCtx, w, h, 'rgba(201, 147, 98, 0.08)');

    const bits = getParamVal('crushBits', 12);
    const downsample = getParamVal('crushRate', getParamVal('crushDownsample', 2));
    const drive = getParamVal('crushDrive', 6);
    const mix = getParamVal('crushMix', 100);

    const activePresetBtn = document.querySelector('[data-grp="crushDither"].active');
    const presetName = activePresetBtn ? activePresetBtn.textContent : 'SP-1200';

    const isLive = getIsLiveAudioActive();
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;

    // Top Header Status Banner
    crushCtx.font = '700 8px "Archivo", sans-serif';
    crushCtx.fillStyle = '#b29b69';
    crushCtx.textAlign = 'left';
    crushCtx.fillText(`${presetName}  •  BITS ${bits.toFixed(1)}  •  REDUCE ${downsample.toFixed(0)}X  •  DRIVE +${drive.toFixed(1)}dB`, 10, 14);

    // 1. DAC QUANTIZATION BIT LADDER (x: 10 to 45)
    const ladderX = 15, ladderW = 25, ladderTopY = 24, ladderH = h - 30;
    const bitSteps = Math.max(2, Math.min(16, Math.round(bits)));
    const stepH = ladderH / bitSteps;

    for (let b = 0; b < bitSteps; b++) {
      const stepY = ladderTopY + b * stepH;
      crushCtx.fillStyle = (b / bitSteps) > (1 - (livePeak * (bits / 16))) ? '#b29b69' : '#1e293b';
      crushCtx.fillRect(ladderX, stepY + 1, ladderW, stepH - 2);
      crushCtx.strokeStyle = '#334155';
      crushCtx.lineWidth = 1;
      crushCtx.strokeRect(ladderX, stepY + 1, ladderW, stepH - 2);
    }

    // 2. STAIRCASE QUANTIZATION WAVEFORM (x: 55 to 330)
    const waveX = 55, waveW = 275, waveCy = h / 2 + 5;
    crushCtx.strokeStyle = 'rgba(178, 155, 105, 0.12)';
    crushCtx.lineWidth = 1;
    crushCtx.strokeRect(waveX, 24, waveW, h - 30);

    crushCtx.beginPath();
    crushCtx.strokeStyle = '#b29b69';
    crushCtx.lineWidth = 2.2;
    crushCtx.shadowColor = '#b29b69';
    crushCtx.shadowBlur = 6;

    const sampleStep = Math.max(2, Math.round(downsample * 2.2));
    const quantLevels = Math.pow(2, Math.max(1, bits - 1));
    let currentY = waveCy;

    for (let x = 0; x < waveW; x += sampleStep) {
      if (x % sampleStep === 0) {
        const rawWave = Math.sin(x * 0.03 + frameCount * 0.1) * (0.6 + (drive / 24) * 0.4) * (isLive ? livePeak : 1);
        const quantized = Math.floor(rawWave * quantLevels + 0.5) / quantLevels;
        currentY = waveCy - quantized * (h * 0.32);
      }
      if (x === 0) crushCtx.moveTo(waveX + x, currentY);
      else {
        crushCtx.lineTo(waveX + x, currentY);
        crushCtx.lineTo(waveX + x + sampleStep, currentY);
      }
    }
    crushCtx.stroke();
    crushCtx.shadowBlur = 0;
  }

  // 9. HALFTIME TAPE (INTERACTIVE: SMOOTH, MIX)
  const halftimeCanvas = document.getElementById('halftimeCanvas');
  const halftimeCtx = halftimeCanvas ? halftimeCanvas.getContext('2d') : null;

  function renderHalftime() {
    if (!halftimeCtx || cardBypassState['halftime']) return;
    const w = halftimeCanvas.width, h = halftimeCanvas.height;
    halftimeCtx.clearRect(0, 0, w, h);
    drawHudGrid(halftimeCtx, w, h, 'rgba(201, 130, 79, 0.08)');

    const windowVal = getParamVal('htWindow', 350);
    const smoothVal = getParamVal('htSmooth', 35);
    const mixVal = getParamVal('htMix', 100);

    const activeSpeedBtn = document.querySelector('[data-grp="htSpeed"].active');
    const speedMode = activeSpeedBtn ? activeSpeedBtn.textContent : '1/2 SPEED';

    const activeBarsBtn = document.querySelector('[data-grp="htBars"].active');
    const barsMode = activeBarsBtn ? activeBarsBtn.textContent : '1 BAR';

    const isLive = getIsLiveAudioActive();
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;

    // Top Header Status Banner
    halftimeCtx.font = '700 8px "Archivo", sans-serif';
    halftimeCtx.fillStyle = '#c9824f';
    halftimeCtx.textAlign = 'left';
    halftimeCtx.fillText(`${speedMode}  •  ${barsMode}  •  SMOOTH ${smoothVal.toFixed(0)}ms  •  MIX ${mixVal.toFixed(0)}%`, 10, 14);

    const isQuarterSpeed = speedMode.includes('1/4');
    const speedFactor = isQuarterSpeed ? 0.015 : 0.03;
    const waveAmp = (mixVal / 100) * (h * 0.32) * (isLive ? livePeak : 1);

    // 1. Slow Pitch-Down Waveform Oscilloscope Trace
    halftimeCtx.beginPath();
    halftimeCtx.strokeStyle = '#c9824f';
    halftimeCtx.lineWidth = 2.2;
    halftimeCtx.shadowColor = '#c9824f';
    halftimeCtx.shadowBlur = 6;

    for (let x = 0; x < w; x += 2) {
      const slowY = h / 2 + 5 + Math.sin(x * 0.02 + frameCount * speedFactor) * waveAmp;
      if (x === 0) halftimeCtx.moveTo(x, slowY);
      else halftimeCtx.lineTo(x, slowY);
    }
    halftimeCtx.stroke();
    halftimeCtx.shadowBlur = 0;

    // 2. Dual-Ring Grain Buffer Reader Head Sweeps & Window Crossfade Zone
    const head1X = (frameCount * 1.5) % w;
    const head2X = (head1X + w / 2) % w;
    const glowWidth = 1 + (smoothVal / 100) * 8;

    [head1X, head2X].forEach(hx => {
      halftimeCtx.beginPath();
      halftimeCtx.moveTo(hx, 22);
      halftimeCtx.lineTo(hx, h);
      halftimeCtx.strokeStyle = 'rgba(201, 130, 79, 0.85)';
      halftimeCtx.lineWidth = glowWidth;
      halftimeCtx.stroke();

      // Read Head Indicator Cap
      halftimeCtx.fillStyle = '#c9824f';
      halftimeCtx.beginPath();
      halftimeCtx.arc(hx, 22, 3, 0, Math.PI * 2);
      halftimeCtx.fill();
    });
  }

  // 10. MODULATION SUITE (INDEPENDENT CHORUS / FLANGER / FLANGUS ENABLES)
  const modCanvas = document.getElementById('modCanvas');
  const modCtx = modCanvas ? modCanvas.getContext('2d') : null;

  function renderModulationFX() {
    if (!modCtx || cardBypassState['modulation']) return;
    const w = modCanvas.width, h = modCanvas.height;
    modCtx.clearRect(0, 0, w, h);
    drawHudGrid(modCtx, w, h, 'rgba(130, 121, 143, 0.07)');

    const chorusEnabled = document.querySelector('[data-grp="modChorusOn"]')?.classList.contains('active') ?? false;
    const flangerEnabled = document.querySelector('[data-grp="modFlangerOn"]')?.classList.contains('active') ?? false;
    const flangusEnabled = document.querySelector('[data-grp="modFlangusOn"]')?.classList.contains('active') ?? false;
    const enabledModes = [
      chorusEnabled ? 'CE-1' : '',
      flangerEnabled ? 'FLANGER' : '',
      flangusEnabled ? 'FLANGUS' : ''
    ].filter(Boolean);
    const modMode = enabledModes.length > 0 ? enabledModes.join(' + ') : 'ALL FX OFF';

    const rateVal = getParamVal('modRate', 1.5);
    const depthVal = getParamVal('modDepth', 65);
    const feedbackVal = getParamVal('modFeedback', 40);
    const mixVal = getParamVal('modMix', 50);
    const isLive = getIsLiveAudioActive();

    const lfoSpeed = rateVal * 0.04;
    const livePeak = isLive ? window.realtimeAudioMeters.peakL : 1.0;
    const ampHeight = (depthVal / 100) * (h * 0.32) * (isLive ? livePeak : 1);
    const mixAlpha = Math.max(0.2, mixVal / 100);

    // Top Header Status Banner
    modCtx.font = '700 8px "Archivo", sans-serif';
    modCtx.fillStyle = '#82798f';
    modCtx.textAlign = 'left';
    modCtx.fillText(`${modMode}  •  RATE ${rateVal.toFixed(2)}Hz  •  DEPTH ${depthVal.toFixed(0)}%  •  FBACK ${feedbackVal.toFixed(0)}%`, 10, 14);

    if (flangusEnabled) {
      // 3-Voice Ensemble (120-degree phase spread)
      const voices = [
        { phase: 0, color: '#82798f', width: 2.5 },
        { phase: (Math.PI * 2) / 3, color: '#c9824f', width: 1.8 },
        { phase: (Math.PI * 4) / 3, color: '#b29b69', width: 1.5 }
      ];

      voices.forEach(v => {
        modCtx.beginPath();
        modCtx.strokeStyle = v.color;
        modCtx.lineWidth = v.width;

        for (let x = 0; x < w; x += 2) {
          const y = h / 2 + 5 + Math.sin(x * 0.03 + frameCount * lfoSpeed + v.phase) * ampHeight * mixAlpha;
          if (x === 0) modCtx.moveTo(x, y);
          else modCtx.lineTo(x, y);
        }
        modCtx.stroke();
      });
    }

    if (flangerEnabled) {
      // Jet-Plane Comb Filter Notches with High Feedback Spikes
      const sweepPos = Math.sin(frameCount * lfoSpeed) * (w * 0.4) + (w * 0.5);
      const feedbackSpikes = Math.floor(4 + (Math.abs(feedbackVal) / 95) * 10);

      modCtx.beginPath();
      modCtx.strokeStyle = '#82798f';
      modCtx.lineWidth = 2.2;

      for (let x = 0; x < w; x += 3) {
        const notchFactor = Math.abs(Math.sin((x - sweepPos) * 0.08));
        const notchY = h - (notchFactor * ampHeight * 1.8 + 12);

        if (x === 0) modCtx.moveTo(x, notchY);
        else modCtx.lineTo(x, notchY);
      }
      modCtx.stroke();

      for (let s = 0; s < feedbackSpikes; s++) {
        const sx = (sweepPos + (s - feedbackSpikes / 2) * 16 + w) % w;
        modCtx.beginPath();
        modCtx.moveTo(sx, h);
        modCtx.lineTo(sx, h - ampHeight * 1.8);
        modCtx.strokeStyle = `rgba(191, 109, 112, ${(0.3 + (Math.abs(feedbackVal) / 95) * 0.6).toFixed(2)})`;
        modCtx.lineWidth = 1.5;
        modCtx.stroke();
      }
    }

    if (chorusEnabled) {
      // Boss CE-1 Stereo Analog Chorus
      const voices = [
        { phase: 0, color: '#82798f', width: 2.5 },
        { phase: Math.PI / 2, color: 'rgba(201, 130, 79, 0.75)', width: 1.8 }
      ];

      voices.forEach(v => {
        modCtx.beginPath();
        modCtx.strokeStyle = v.color;
        modCtx.lineWidth = v.width;

        for (let x = 0; x < w; x += 2) {
          const y = h / 2 + 5 + Math.sin(x * 0.035 + frameCount * lfoSpeed + v.phase) * ampHeight * mixAlpha;
          if (x === 0) modCtx.moveTo(x, y);
          else modCtx.lineTo(x, y);
        }
        modCtx.stroke();
      });
    }
  }

  // 11. MASTER MONITOR (UNIVERSAL STREAMING LOUDNESS)
  const scopeCanvas = document.getElementById('scopeCanvas');
  const scopeCtx = scopeCanvas ? scopeCanvas.getContext('2d') : null;

  function renderScope() {
    if (!scopeCtx || cardBypassState['master']) return;

    // Match the backing store to the canvas's real CSS size. A fixed 640x225
    // bitmap stretched into the tall master bay distorted every glyph and arc.
    const bounds = scopeCanvas.getBoundingClientRect();
    const w = Math.max(1, Math.round(bounds.width));
    const h = Math.max(1, Math.round(bounds.height));
    const pixelRatio = Math.min(2, Math.max(1, window.devicePixelRatio || 1));
    const backingWidth = Math.round(w * pixelRatio);
    const backingHeight = Math.round(h * pixelRatio);
    if (scopeCanvas.width !== backingWidth || scopeCanvas.height !== backingHeight) {
      scopeCanvas.width = backingWidth;
      scopeCanvas.height = backingHeight;
    }
    scopeCtx.setTransform(pixelRatio, 0, 0, pixelRatio, 0, 0);
    scopeCtx.clearRect(0, 0, w, h);
    drawHudGrid(scopeCtx, w, h, 'rgba(201, 130, 79, 0.045)');

    const isLive = getIsLiveAudioActive();
    const currentLufs = isLive ? window.realtimeAudioMeters.lufsI : -100;
    const currentLufsM = isLive ? window.realtimeAudioMeters.lufsM : -100;
    const truePeakMax = isLive ? window.realtimeAudioMeters.truePeakMax : -100;
    const hasMeasurement = currentLufs > -90;
    const fmt = value => value > -90 ? value.toFixed(1) : '--.-';

    // Two clean metric columns keep units attached to their values without
    // repeating the same measurement elsewhere on the display.
    const pad = 12;
    const columnGap = 16;
    const columnWidth = (w - pad * 2 - columnGap) / 2;
    const truePeakX = pad + columnWidth + columnGap;
    const valueFontSize = Math.max(25, Math.min(34, w * 0.078));
    scopeCtx.textAlign = 'left';
    scopeCtx.fillStyle = '#6c7d91';
    scopeCtx.font = '800 8px "Archivo", sans-serif';
    scopeCtx.fillText('INTEGRATED LOUDNESS', pad, 16);
    scopeCtx.fillText('MAX TRUE PEAK', truePeakX, 16);

    const integratedText = fmt(currentLufs);
    scopeCtx.fillStyle = '#ffffff';
    scopeCtx.font = `800 ${valueFontSize}px "Archivo", sans-serif`;
    scopeCtx.fillText(integratedText, pad, 51);
    const integratedWidth = scopeCtx.measureText(integratedText).width;
    scopeCtx.fillStyle = '#7f91a6';
    scopeCtx.font = '800 8px "Archivo", sans-serif';
    scopeCtx.fillText('LUFS-I', pad + integratedWidth + 7, 49);

    const truePeakText = fmt(truePeakMax);
    scopeCtx.fillStyle = truePeakMax > -1.0 ? '#bf6d70' : '#c9824f';
    scopeCtx.font = `800 ${valueFontSize}px "Archivo", sans-serif`;
    scopeCtx.fillText(truePeakText, truePeakX, 51);
    const truePeakWidth = scopeCtx.measureText(truePeakText).width;
    scopeCtx.fillStyle = '#7f91a6';
    scopeCtx.font = '800 8px "Archivo", sans-serif';
    scopeCtx.fillText('dBTP', truePeakX + truePeakWidth + 7, 49);

    scopeCtx.fillStyle = '#9eb1c6';
    scopeCtx.font = '700 8px "Archivo", sans-serif';
    scopeCtx.fillText(`MOMENTARY  ${fmt(currentLufsM)} LUFS`, pad, 70);
    scopeCtx.fillStyle = '#526579';
    scopeCtx.fillText('HELD UNTIL RESET', truePeakX, 70);

    scopeCtx.strokeStyle = 'rgba(201, 130, 79, 0.13)';
    scopeCtx.lineWidth = 1;
    scopeCtx.beginPath();
    scopeCtx.moveTo(w / 2, 12);
    scopeCtx.lineTo(w / 2, 76);
    scopeCtx.stroke();

    let statusText = 'RESET, THEN PLAY THE FULL SONG';
    let statusColor = '#6c7d91';
    if (hasMeasurement) {
      if (truePeakMax > -1.0) {
        statusText = 'LOWER OUTPUT • TRUE PEAK TOO HIGH';
        statusColor = '#bf6d70';
      } else if (currentLufs > -14.0 && truePeakMax > -2.0) {
        statusText = 'LOUD MASTER • AIM BELOW -2 dBTP';
        statusColor = '#c99362';
      } else if (currentLufs > -12.0) {
        statusText = 'LOUD • STREAMS WILL TURN IT DOWN';
        statusColor = '#c99362';
      } else if (currentLufs < -16.0) {
        statusText = 'QUIET • STREAMS MAY TURN IT UP';
        statusColor = '#c9824f';
      } else {
        statusText = 'STREAMING READY';
        statusColor = '#789582';
      }
    }

    const statusY = 84;
    const statusH = 34;
    scopeCtx.fillStyle = `${statusColor}18`;
    scopeCtx.fillRect (pad, statusY, w - pad * 2, statusH);
    scopeCtx.strokeStyle = `${statusColor}88`;
    scopeCtx.lineWidth = 1;
    scopeCtx.strokeRect (pad, statusY, w - pad * 2, statusH);
    scopeCtx.fillStyle = statusColor;
    scopeCtx.font = '800 9px "Archivo", sans-serif';
    scopeCtx.fillText(statusText, pad + 9, statusY + 21);

    // Wide scale keeps loud modern masters visible. The two service lines are
    // reference markers only; the underlying measurement remains universal.
    const scaleMin = -24;
    const scaleMax = -8;
    const lufsY = Math.max(statusY + statusH + 24, Math.round(h * 0.59));
    const lufsH = 22;
    const lufsPct = Math.max(0, Math.min(1, (currentLufs - scaleMin) / (scaleMax - scaleMin)));
    const meterWidth = w - pad * 2;
    const fillWidth = lufsPct * meterWidth;

    scopeCtx.fillStyle = '#04080e';
    scopeCtx.fillRect(pad, lufsY, meterWidth, lufsH);
    scopeCtx.strokeStyle = 'rgba(201, 130, 79, 0.3)';
    scopeCtx.lineWidth = 1;
    scopeCtx.strokeRect(pad, lufsY, meterWidth, lufsH);

    const appleX = pad + ((-16 - scaleMin) / (scaleMax - scaleMin)) * meterWidth;
    const spotifyX = pad + ((-14 - scaleMin) / (scaleMax - scaleMin)) * meterWidth;
    const guideEndX = pad + ((-12 - scaleMin) / (scaleMax - scaleMin)) * meterWidth;
    scopeCtx.fillStyle = 'rgba(120, 149, 130, 0.07)';
    scopeCtx.fillRect(appleX, lufsY + 1, guideEndX - appleX, lufsH - 2);

    const lufsGrad = scopeCtx.createLinearGradient(pad, 0, w - pad, 0);
    lufsGrad.addColorStop(0, '#c9824f');
    lufsGrad.addColorStop(0.44, '#789582');
    lufsGrad.addColorStop(0.55, '#c99362');
    lufsGrad.addColorStop(1, '#bf6d70');

    scopeCtx.fillStyle = lufsGrad;
    scopeCtx.fillRect(pad + 1, lufsY + 1, Math.max(0, fillWidth - 2), lufsH - 2);

    // Approximate Apple Sound Check reference (~-16 LUFS)
    scopeCtx.beginPath();
    scopeCtx.moveTo(appleX, lufsY - 5); scopeCtx.lineTo(appleX, lufsY + lufsH + 5);
    scopeCtx.strokeStyle = '#c9824f'; scopeCtx.lineWidth = 2; scopeCtx.stroke();

    // Spotify Normal reference (-14 LUFS)
    scopeCtx.beginPath();
    scopeCtx.moveTo(spotifyX, lufsY - 5); scopeCtx.lineTo(spotifyX, lufsY + lufsH + 5);
    scopeCtx.strokeStyle = '#789582'; scopeCtx.lineWidth = 2; scopeCtx.stroke();

    scopeCtx.font = '800 8px "Archivo", sans-serif';
    scopeCtx.fillStyle = '#ffffff';
    scopeCtx.textAlign = 'center';
    scopeCtx.fillText(`${fmt(currentLufs)} LUFS`, w / 2, lufsY + 15);
    scopeCtx.fillStyle = '#c9824f';
    scopeCtx.font = '800 7px "Archivo", sans-serif';
    scopeCtx.fillText('APPLE  ~ -16', appleX - 30, lufsY - 8);
    scopeCtx.fillStyle = '#789582';
    scopeCtx.fillText('SPOTIFY  -14', spotifyX + 33, lufsY - 8);

    const guideY = lufsY + lufsH + 24;
    scopeCtx.textAlign = 'left';
    scopeCtx.fillStyle = '#526579';
    scopeCtx.font = '800 6.5px "Archivo", sans-serif';
    scopeCtx.fillText('UNIVERSAL GUIDE RANGE', pad, guideY);
    scopeCtx.fillText('TRUE PEAK GUIDE', truePeakX, guideY);
    scopeCtx.fillStyle = '#d7e3ee';
    scopeCtx.font = '800 9px "Archivo", sans-serif';
    scopeCtx.fillText('-16 TO -12 LUFS', pad, guideY + 15);
    scopeCtx.fillText('KEEP BELOW -1 dBTP', truePeakX, guideY + 15);

    scopeCtx.fillStyle = '#526579';
    scopeCtx.font = '700 6.5px "Archivo", sans-serif';
    scopeCtx.textAlign = 'center';
    scopeCtx.fillText('SERVICE PLAYBACK REFERENCES • NOT HARD MASTERING TARGETS', w / 2, h - 9);
  }

  // Master Gain Vertical Stereo LED Meters scale with real-time peak audio
  function updateMasterGainMeters() {
    if (cardBypassState['master']) return;
    const barL = document.getElementById('masterLedL');
    const barR = document.getElementById('masterLedR');
    if (!barL || !barR) return;

    const isLive = getIsLiveAudioActive();
    let levelL = 0;
    let levelR = 0;

    if (isLive) {
      levelL = Math.min(12, Math.max(0, Math.floor(window.realtimeAudioMeters.peakL * 12)));
      levelR = Math.min(12, Math.max(0, Math.floor(window.realtimeAudioMeters.peakR * 12)));
    }

    const segsL = Array.from(barL.children);
    const segsR = Array.from(barR.children);

    segsL.forEach((seg, i) => {
      const segNum = 12 - i;
      if (segNum <= levelL) seg.classList.add('active'); else seg.classList.remove('active');
    });

    segsR.forEach((seg, i) => {
      const segNum = 12 - i;
      if (segNum <= levelR) seg.classList.add('active'); else seg.classList.remove('active');
    });
  }

  // ANIMATED SCI-FI DOCK TAB PREVIEW CANVAS RENDERER
  function renderMiniDockCanvases() {
    dockModuleList.forEach(mod => {
      const obj = miniCanvases[mod.id];
      if (!obj || !obj.ctx) return;

      const tab = document.querySelector(`.dock-tab[data-mod-id="${mod.id}"]`);
      if (!tab || tab.style.display === 'none') return;

      const ctx = obj.ctx;
      const w = obj.canvas.width;
      const h = obj.canvas.height;

      ctx.clearRect(0, 0, w, h);
      ctx.fillStyle = '#030509';
      ctx.fillRect(0, 0, w, h);

      ctx.strokeStyle = 'rgba(255, 255, 255, 0.06)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2);
      ctx.stroke();

      ctx.strokeStyle = mod.color;
      ctx.fillStyle = mod.color;
      ctx.lineWidth = 1.5;

      if (mod.id === 'eq') {
        for (let b = 0; b < 5; b++) {
          const barH = 4 + Math.sin(frameCount * 0.12 + b) * 6 + 6;
          const bx = 16 + b * 12;
          ctx.fillRect(bx, h - barH - 2, 7, barH);
        }
      } else if (mod.id === 'comp') {
        const cx = w / 2, cy = h + 5;
        ctx.beginPath(); ctx.arc(cx, cy, 18, -Math.PI * 0.7, -Math.PI * 0.3); ctx.stroke();
        const ang = -Math.PI * 0.5 + Math.sin(frameCount * 0.08) * 0.3;
        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ang) * 16, cy + Math.sin(ang) * 16); ctx.stroke();
      } else if (mod.id === 'limiter') {
        ctx.beginPath();
        for (let x = 0; x < w; x += 2) {
          const y = h / 2 + Math.sin(x * 0.15 + frameCount * 0.15) * 8;
          const clampedY = Math.max(4, y);
          if (x === 0) ctx.moveTo(x, clampedY); else ctx.lineTo(x, clampedY);
        }
        ctx.stroke();
        ctx.strokeStyle = '#bf6d70'; ctx.beginPath(); ctx.moveTo(0, 4); ctx.lineTo(w, 4); ctx.stroke();
      } else if (mod.id === 'delay') {
        const angle = frameCount * 0.08;
        [20, 66].forEach(cx => {
          ctx.beginPath(); ctx.arc(cx, h / 2, 7, 0, Math.PI * 2); ctx.stroke();
          ctx.beginPath(); ctx.arc(cx, h / 2, 3, 0, Math.PI * 2); ctx.fill();
        });
        ctx.beginPath(); ctx.moveTo(20, h / 2 + 7); ctx.lineTo(66, h / 2 + 7); ctx.stroke();
      } else if (mod.id === 'amp') {
        [28, 58].forEach(tx => {
          ctx.beginPath(); ctx.arc(tx, h / 2, 4, 0, Math.PI * 2);
          ctx.shadowColor = '#c99362'; ctx.shadowBlur = 4; ctx.fillStyle = '#c99362'; ctx.fill(); ctx.shadowBlur = 0;
          ctx.strokeStyle = 'rgba(255,255,255,0.4)'; ctx.strokeRect(tx - 5, 2, 10, h - 4);
        });
      } else if (mod.id === 'drive') {
        ctx.beginPath();
        for (let x = 0; x < w; x += 2) {
          const y = h / 2 - Math.tanh(Math.sin(x * 0.1 + frameCount * 0.1) * 2) * 8;
          if (x === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();
      } else if (mod.id === 'reverb') {
        const cx = w / 2, cy = h / 2;
        const r = (frameCount * 0.8) % 18;
        ctx.beginPath(); ctx.ellipse(cx, cy, r, r * 0.4, 0, 0, Math.PI * 2); ctx.stroke();
      } else if (mod.id === 'imager') {
        const cx = w / 2, cy = h / 2;
        ctx.beginPath(); ctx.arc(cx, cy, 9, 0, Math.PI * 2); ctx.strokeStyle = 'rgba(201,130,79,0.3)'; ctx.stroke();
        for (let p = 0; p < 8; p++) {
          const px = cx + Math.sin(frameCount * 0.1 + p) * 7;
          const py = cy + Math.cos(2 * (frameCount * 0.1 + p)) * 5;
          ctx.fillRect(px, py, 1.5, 1.5);
        }
      } else if (mod.id === 'crusher') {
        ctx.beginPath();
        for (let x = 0; x < w; x += 8) {
          const stepY = h / 2 + (Math.sin(x * 0.1 + frameCount * 0.1) > 0 ? 6 : -6);
          ctx.lineTo(x, stepY); ctx.lineTo(x + 8, stepY);
        }
        ctx.stroke();
      } else if (mod.id === 'halftime') {
        ctx.beginPath();
        for (let x = 0; x < w; x += 2) {
          const y = h / 2 + Math.sin(x * 0.05 + frameCount * 0.04) * 8;
          if (x === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();
        const px = (frameCount * 1.5) % w;
        ctx.beginPath(); ctx.moveTo(px, 0); ctx.lineTo(px, h); ctx.strokeStyle = '#ffffff'; ctx.stroke();
      } else if (mod.id === 'modulation') {
        for (let v = 0; v < 2; v++) {
          ctx.beginPath();
          ctx.strokeStyle = v === 0 ? mod.color : 'rgba(201, 147, 98, 0.4)';
          for (let x = 0; x < w; x += 2) {
            const y = h / 2 + Math.sin(x * 0.08 + frameCount * 0.08 + v * 1.5) * 7;
            if (x === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
          }
          ctx.stroke();
        }
      }
    });
  }

  // Header Stereo LED VU Meter Animation
  function updateHeaderVUMeters() {
    const barL = document.getElementById('vuBarL');
    const barR = document.getElementById('vuBarR');
    if (!barL || !barR) return;

    const isLive = getIsLiveAudioActive();
    let levelL = 0, levelR = 0;

    if (isLive) {
      const pkL = window.realtimeAudioMeters.peakL;
      const pkR = window.realtimeAudioMeters.peakR;
      levelL = Math.min(12, Math.floor(pkL * 12));
      levelR = Math.min(12, Math.floor(pkR * 12));
    }

    const segsL = Array.from(barL.children);
    const segsR = Array.from(barR.children);

    segsL.forEach((seg, i) => {
      if (i < levelL) seg.classList.add('active');
      else seg.classList.remove('active');
    });

    segsR.forEach((seg, i) => {
      if (i < levelR) seg.classList.add('active');
      else seg.classList.remove('active');
    });
  }

  // Limiter Vertical 12-Segment LED Peak Meters (L, R, GR)
  function updateLimiterLEDMeters() {
    if (cardBypassState['limiter']) return;
    const barL = document.getElementById('limLedL');
    const barR = document.getElementById('limLedR');
    const barGR = document.getElementById('limLedGR');
    if (!barL || !barR || !barGR) return;

    const isLive = getIsLiveAudioActive();
    let levelL = 0;
    let levelR = 0;
    let grActiveSegments = 0;

    if (isLive) {
      levelL = Math.min(12, Math.floor(window.realtimeAudioMeters.peakL * 12));
      levelR = Math.min(12, Math.floor(window.realtimeAudioMeters.peakR * 12));
      grActiveSegments = Math.min(12, Math.floor(Math.abs(window.realtimeAudioMeters.limGr) * 2));
    }

    const segsL = Array.from(barL.children);
    const segsR = Array.from(barR.children);
    const segsGR = Array.from(barGR.children);

    segsL.forEach((seg, i) => {
      const segNum = 12 - i;
      if (segNum <= levelL) seg.classList.add('active'); else seg.classList.remove('active');
    });

    segsR.forEach((seg, i) => {
      const segNum = 12 - i;
      if (segNum <= levelR) seg.classList.add('active'); else seg.classList.remove('active');
    });

    segsGR.forEach((seg, i) => {
      if (i < grActiveSegments) seg.classList.add('active'); else seg.classList.remove('active');
    });
  }

  // LIVE METER ANIMATION FOR EACH EQ BAND IN EACH FADER
  function updateEQBandLEDMeters() {
    if (cardBypassState['eq']) return;

    const isLive = getIsLiveAudioActive();

    const eqBands = graphicEqBands.map((band, index) => ({
      id: `eqMeter-${band.uiId}`,
      gainParam: band.uiId,
      speed: 0.075 + index * 0.009,
      phase: band.phase
    }));

    eqBands.forEach(b => {
      const bar = document.getElementById(b.id);
      if (!bar) return;

      const gain = getParamVal(b.gainParam, 0);
      const baseEnergy = isLive ? window.realtimeAudioMeters.peakL : 0;

      const gainOffset = (gain / 12) * 5;
      const activeSegCount = isLive
        ? Math.min(16, Math.max(0, Math.floor(baseEnergy * 10 + gainOffset)))
        : 0;

      const segs = Array.from(bar.children);
      segs.forEach((seg, i) => {
        const segNum = 16 - i;
        if (segNum <= activeSegCount) seg.classList.add('active');
        else seg.classList.remove('active');
      });
    });
  }

  // ---- 11. DYNAMIC SCI-FI HUD CURSOR & HOVER RETICLE ENGINE -----------------
  let cursorDot = document.querySelector('.custom-cursor-dot');
  let cursorRing = document.querySelector('.custom-cursor-ring');

  if (!cursorDot) {
    cursorDot = document.createElement('div');
    cursorDot.className = 'custom-cursor-dot';
    document.body.appendChild(cursorDot);
  }

  if (!cursorRing) {
    cursorRing = document.createElement('div');
    cursorRing.className = 'custom-cursor-ring';
    document.body.appendChild(cursorRing);
  }

  let mouseX = window.innerWidth / 2;
  let mouseY = window.innerHeight / 2;
  let ringX = mouseX;
  let ringY = mouseY;

  window.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;

    if (cursorDot) {
      cursorDot.style.left = `${mouseX}px`;
      cursorDot.style.top = `${mouseY}px`;
    }

    const interactiveEl = e.target.closest(
      '.hw-rotary-knob, .fader-track-slot, .scifi-power-btn, .scifi-toggle-btn, .flow-node-item, .dock-tab, .card-remove-btn, button, .scifi-btn'
    );

    if (interactiveEl) {
      document.body.classList.add('cursor-hovering');

      const cardSlot = interactiveEl.closest('.sortable-slot, [data-flow-node-id], [data-mod-id]');
      let cardId = cardSlot ? (cardSlot.dataset.cardId || cardSlot.dataset.flowNodeId || cardSlot.dataset.modId) : null;
      
      let color = '#c9824f';
      if (cardId && moduleColorMap[cardId]) {
        color = moduleColorMap[cardId].color;
      }

      document.body.style.setProperty('--accent-color', color);
    } else {
      document.body.classList.remove('cursor-hovering');
    }
  });

  window.addEventListener('mousedown', (e) => {
    const pulse = document.createElement('div');
    pulse.className = 'cursor-click-pulse';
    pulse.style.left = `${e.clientX}px`;
    pulse.style.top = `${e.clientY}px`;
    document.body.appendChild(pulse);
    setTimeout(() => pulse.remove(), 450);
  });

  function updateCursorRing() {
    ringX += (mouseX - ringX) * 0.22;
    ringY += (mouseY - ringY) * 0.22;

    if (cursorRing) {
      cursorRing.style.left = `${ringX}px`;
      cursorRing.style.top = `${ringY}px`;
    }
  }

  // ---- 12. MAIN 60FPS ANIMATION LOOP ---------------------------------------
  function animateLoop() {
    frameCount++;

    try { if (slotVisibility['eq']) updateEQBandLEDMeters(); } catch(e){}
    try { if (slotVisibility['comp']) renderCompVuMeter(); } catch(e){}
    try {
      if (slotVisibility['limiter']) {
        renderLimiter();
        updateLimiterLEDMeters();
      }
    } catch(e){}
    try { if (slotVisibility['delay']) renderTapeMachine(); } catch(e){}
    try { if (slotVisibility['amp']) renderAmp(); } catch(e){}
    try { if (slotVisibility['drive']) renderDriveGraph(); } catch(e){}
    try { if (slotVisibility['reverb']) renderReverb3DSpace(); } catch(e){}
    try { if (slotVisibility['imager']) renderImagerRadar(); } catch(e){}
    try { if (slotVisibility['crusher']) renderCrusherSteps(); } catch(e){}
    try { if (slotVisibility['halftime']) renderHalftime(); } catch(e){}
    try { if (slotVisibility['modulation']) renderModulationFX(); } catch(e){}
    try {
      if (slotVisibility['master']) {
        renderScope();
        updateMasterGainMeters();
      }
    } catch(e){}

    try { renderMiniDockCanvases(); } catch(e){}
    try { updateHeaderVUMeters(); } catch(e){}
    try { updateCursorRing(); } catch(e){}

    requestAnimationFrame(animateLoop);
  }

  function applyParameterState(parameterState) {
    if (!parameterState || typeof parameterState !== 'object') return;

    Object.assign(latestParameterState, parameterState);

    let powerStateChanged = false;
    Object.entries(parameterState).forEach(([dspId, plainValue]) => {
      // A message-thread snapshot may have been queued before the UI's latest
      // setParameter event. Never let that stale echo repaint an active drag.
      if (activeDspParameterGestures.has(dspId)) return;
      const uiIds = dspToUiParamMap[dspId];
      if (!uiIds) return;

      uiIds.forEach(uiId => {
        if (uiId.endsWith('_on')) {
          if (uiId === 'comp_on' && nativeCompPowerState) return;
          setCardBypassed(uiId.slice(0, -3), Number(plainValue) < 0.5, false, false);
          powerStateChanged = true;
          return;
        }

        const toggleBinding = toggleGroupBindings[uiId];
        if (toggleBinding) {
          const numericValue = Number(plainValue);
          const buttons = document.querySelectorAll(`.scifi-toggle-btn[data-grp="${uiId}"]`);

          if (toggleBinding.toggle) {
            buttons.forEach((button, index) => {
              const activeValue = toggleBinding.values[index];
              button.classList.toggle('active', Math.abs(activeValue - numericValue) < 0.5);
            });
            return;
          }

          let selectedIndex = 0;
          let selectedDistance = Infinity;
          toggleBinding.values.forEach((candidate, index) => {
            const distance = Math.abs(candidate - numericValue);
            if (distance < selectedDistance) {
              selectedDistance = distance;
              selectedIndex = index;
            }
          });

          buttons.forEach((button, index) => button.classList.toggle('active', index === selectedIndex));
          return;
        }

        const uiValue = fromDspValue(uiId, plainValue);
        if (uiValue === null) return;
        document.querySelectorAll(`[data-param="${uiId}"], [data-fader="${uiId}"]`).forEach(control => {
          if (control.setValue) control.setValue(uiValue, false);
        });
      });
    });

    const delayButtons = document.querySelectorAll('.scifi-toggle-btn[data-grp="delaySync"]');
    const delayMode = Number(latestParameterState.dly_sync) >= 0.5
      ? 2
      : (Number(latestParameterState.dly_pingpong) >= 0.5 ? 1 : 0);
    delayButtons.forEach((button, index) => button.classList.toggle('active', index === delayMode));

    if (powerStateChanged) updateSignalFlowSideRack();
  }

  function applyRackState(rackState) {
    if (!rackState || typeof rackState !== 'object') return;

    let restoredEqRange = Number(rackState.eqRange) === 6 ? 6 : 12;
    const hasOutOfFineRangeBand = graphicEqBands.some(band =>
      Math.abs(Number(latestParameterState[band.dspId])) > 6.0);
    if (restoredEqRange === 6 && hasOutOfFineRangeBand) {
      restoredEqRange = 12;
      persistGraphicEqRange(12);
    }
    selectGraphicEqRangeButton(restoredEqRange);
    setGraphicEqDisplayRange(restoredEqRange, false);

    if (!rackState.hasSavedLayout) {
      // First run of the per-instance layout format: persist the HTML default.
      syncRackOrderToDSP();
      return;
    }

    const visibleCards = Array.isArray(rackState.visibleCards) ? rackState.visibleCards : [];
    const hiddenCards = Array.isArray(rackState.hiddenCards) ? rackState.hiddenCards : [];
    const allSavedCards = [...visibleCards, ...hiddenCards];
    const layoutIsValid = allSavedCards.length === rackCardIds.length
      && new Set(allSavedCards).size === rackCardIds.length
      && rackCardIds.every(cardId => allSavedCards.includes(cardId))
      && visibleCards[visibleCards.length - 1] === 'master'
      && !hiddenCards.includes('master');

    if (!layoutIsValid) return;

    [...visibleCards.filter(cardId => cardId !== 'master'), ...hiddenCards].forEach(cardId => {
      const slot = gridContainer.querySelector(`.sortable-slot[data-card-id="${cardId}"]`);
      if (!slot) return;
      slot.style.display = visibleCards.includes(cardId) ? 'flex' : 'none';
      gridContainer.appendChild(slot);
    });

    ensureMasterAtEnd();
    document.querySelectorAll('.sortable-slot[data-card-id]').forEach(slot => {
      updateDockTabVisibility(slot.dataset.cardId);
    });
    updateSignalFlowSideRack();
    // Re-publish the DOM order to migrate layouts saved before dedicated SAT
    // and MOD processors existed. Identical current layouts are a no-op in C++.
    syncRackOrderToDSP();
  }

  function validateVisibleControlBindings() {
    const missing = new Set();
    const hasMapping = id => Object.prototype.hasOwnProperty.call(uiToDspParamMap, id);

    document.querySelectorAll('[data-param]').forEach(control => {
      if (!hasMapping(control.dataset.param)) missing.add(`parameter:${control.dataset.param}`);
    });
    document.querySelectorAll('[data-fader]').forEach(control => {
      if (!hasMapping(control.dataset.fader)) missing.add(`fader:${control.dataset.fader}`);
    });
    document.querySelectorAll('.scifi-toggle-btn[data-grp]').forEach(control => {
      if (!toggleGroupBindings[control.dataset.grp]) missing.add(`toggle:${control.dataset.grp}`);
    });
    document.querySelectorAll('.scifi-power-btn[data-card]').forEach(control => {
      if (!hasMapping(`${control.dataset.card}_on`)) missing.add(`power:${control.dataset.card}`);
    });

    if (missing.size > 0)
      throw new Error(`Unwired UI controls: ${Array.from(missing).join(', ')}`);
  }

  ensureMasterAtEnd();
  if (!juceBackend) restoreSessionState();

  document.querySelectorAll('.sortable-slot').forEach(slot => {
    updateDockTabVisibility(slot.dataset.cardId);
  });
  updateSignalFlowSideRack();
  validateVisibleControlBindings();

  // Register before announcing readiness so the first full APVTS snapshot
  // cannot race past the frontend listener.
  if (juceBackend?.addEventListener && juceBackend?.emitEvent) {
    juceBackend.addEventListener('parameterState', applyParameterState);
    juceBackend.addEventListener('rackState', applyRackState);
    juceBackend.addEventListener('audioTelemetry', window.onAudioTelemetry);
    juceBackend.addEventListener('presetList', applyPresetList);
    juceBackend.addEventListener('presetSaveResult', applyPresetSaveResult);
    dspSyncEnabled = true;
    juceBackend.emitEvent('frontendReady', {});
  } else {
    // Keep the standalone HTML preview interactive outside JUCE.
    dspSyncEnabled = true;
  }

  animateLoop();

} catch (err) { window.onerror("SYNC ERROR: " + err.message, "", 0, 0, err); }
});
