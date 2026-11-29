(function ($) {
  'use strict';

  // --- Shared Helpers ---
  function toHexColorString(num, len) {
    len = len || 6;
    return '#' + Number(num).toString(16).toUpperCase().padStart(len, '0');
  }

  function loadWifiNetworks(onLoaded) {
    $.ajax({
      url: '/networks',
      type: 'GET',
      dataType: 'json',
      success: function (data) {
        var networkSelect = $('#ssid');
        networkSelect.append($('<option>', {
          value: '',
          text: '-- Offline (AP) Mode --'
        }));
        networkSelect.find('option').get(0).remove();
        networkSelect.val('');

        $.each(data.networks || [], function (_, network) {
          networkSelect.append($('<option>', {
            value: network,
            text: network
          }));
        });

        if (typeof onLoaded === 'function') {
          onLoaded();
        }
      }
    });
  }

  // --- Home Page (index.html) ---
  function initIndexPage() {
    const rgbModeNames = ['Off', 'Static', '2-Color Wave', '2-Color Moving', 'Rainbow', 'Pass-through'];
    const screenNames = ['Overview', 'Temperatures', 'Fans', 'RGB', 'Big Temp'];
    const passthroughNames = { 0: 'FAN_PUMP', 1: 'FAN_1', 2: 'FAN_2', 3: 'FAN_3' };

    let deviceSettings = null;
    let rgbData = null;
    let curvesData = null;
    let isOnline = false;

    function escHtml(str) {
      return String(str == null ? '' : str)
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;');
    }

    function renderOverview() {
      const container = $('#overview-container');
      container.empty();

      // Card 1: Connection & Network
      const connAccent = isOnline ? 'accent-green' : 'accent-red';
      const dotClass = isOnline ? 'online' : 'offline';
      const connLabel = isOnline ? 'Device Online' : 'Disconnected';
      let netLine = 'WiFi: Loading...';
      let mqttLine = 'MQTT: -';
      if (deviceSettings) {
        if (deviceSettings.offline_mode) {
          netLine = 'Mode: Offline (AP Only)';
        } else if (deviceSettings.ssid) {
          netLine = 'WiFi: ' + escHtml(deviceSettings.ssid);
        } else {
          netLine = 'WiFi: Not configured';
        }
        mqttLine = 'MQTT: ' + (deviceSettings.mqtt_enable ? 'Enabled' : 'Off');
      }
      container.append(`
        <div class="dash-card ${connAccent}">
          <div class="dash-card-label">Connection &amp; Network</div>
          <div class="dash-card-line"><span class="status-dot ${dotClass}"></span><span>${connLabel}</span></div>
          <div class="dash-card-line">${netLine}</div>
          <div class="dash-card-sub">${mqttLine}</div>
        </div>
      `);

      // Card 2: RGB Lighting
      const led0 = rgbData && rgbData.LED_0 ? rgbData.LED_0 : { mode: 0 };
      const led1 = rgbData && rgbData.LED_1 ? rgbData.LED_1 : { mode: 0 };
      const anyRgbOn = (led0.mode && led0.mode != 0) || (led1.mode && led1.mode != 0);
      function rgbLine(idx, led) {
        const m = parseInt(led.mode || 0, 10);
        const modeTxt = rgbModeNames[m] || 'Unknown';
        let swatches = '';
        if (m !== 0 && m !== 4 && led.start_color !== undefined) {
          swatches += `<span class="rgb-swatch" style="background:${toHexColorString(led.start_color)}"></span>`;
          if ((m === 2 || m === 3) && led.end_color !== undefined) {
            swatches += `<span class="rgb-swatch" style="background:${toHexColorString(led.end_color)}"></span>`;
          }
        }
        return `<div class="dash-card-line"><span>ARGB #${idx}: ${modeTxt}</span>${swatches}</div>`;
      }
      container.append(`
        <div class="dash-card ${anyRgbOn ? 'accent-purple' : 'accent-slate'}">
          <div class="dash-card-label">RGB Lighting</div>
          ${rgbLine(1, led0)}
          ${rgbLine(2, led1)}
        </div>
      `);

      // Card 3: Device & Display
      const scr = deviceSettings ? (screenNames[deviceSettings.current_screen] || 'Overview') : '-';
      const pt = deviceSettings && passthroughNames[deviceSettings.fan_passthrough]
        ? passthroughNames[deviceSettings.fan_passthrough]
        : 'None';
      const host = deviceSettings && deviceSettings.hostname ? escHtml(deviceSettings.hostname) : 'waku-ctl.local';
      container.append(`
        <div class="dash-card accent-blue">
          <div class="dash-card-label">Device &amp; Display</div>
          <div class="dash-card-line">Screen: ${scr}</div>
          <div class="dash-card-line">Passthrough: ${pt}</div>
          <div class="dash-card-sub">Host: ${host}</div>
        </div>
      `);
    }

    function formatTempVal(v) {
      return Math.abs(v) > 0 ? (Math.round((v + Number.EPSILON) * 100) / 100) : null;
    }

    function updateData() {
      $.ajax({
        url: '/get-data',
        type: 'GET',
        dataType: 'json',
        success: function (response) {
          isOnline = true;
          renderOverview();

          const data = response.data || {};
          const units = response.units || 'C';
          const tempsContainer = $('#temps-container');
          const deltasContainer = $('#deltas-container');
          const fansContainer = $('#fans-container');
          tempsContainer.empty();
          deltasContainer.empty();
          fansContainer.empty();

          if (data.temps) {
            const primary = [
              { key: 'TEMP_1', label: 'Sensor 0' },
              { key: 'TEMP_2', label: 'Sensor 1' },
              { key: 'TEMP_3', label: 'Sensor 2' }
            ];
            primary.forEach(function (item) {
              const val = formatTempVal(data.temps[item.key]);
              const txt = val !== null ? `${val} °${units}` : 'N/A';
              tempsContainer.append(`
                <div class="dash-card accent-orange">
                  <div class="dash-card-label">${item.label}</div>
                  <div class="dash-card-value">${txt}</div>
                </div>
              `);
            });

            const deltas = [
              { key: 'DELTA_T1_T2', label: 'Delta T1 - T2' },
              { key: 'DELTA_T1_T3', label: 'Delta T1 - T3' },
              { key: 'DELTA_T2_T3', label: 'Delta T2 - T3' }
            ];
            deltas.forEach(function (item) {
              const val = formatTempVal(data.temps[item.key]);
              const txt = val !== null ? `${val} °${units}` : 'N/A';
              deltasContainer.append(`
                <div class="dash-card accent-amber">
                  <div class="dash-card-label">${item.label}</div>
                  <div class="dash-card-value compact">${txt}</div>
                </div>
              `);
            });
          }

          if (data.fans) {
            const fanDefs = [
              { dataKey: 'FAN_PUMP', cfgKey: 'FAN_0', label: 'Pump (FAN 0)' },
              { dataKey: 'FAN_1',    cfgKey: 'FAN_1', label: 'Fan 1' },
              { dataKey: 'FAN_2',    cfgKey: 'FAN_2', label: 'Fan 2' },
              { dataKey: 'FAN_3',    cfgKey: 'FAN_3', label: 'Fan 3' }
            ];
            fanDefs.forEach(function (item) {
              const rpm = data.fans[item.dataKey] !== undefined ? data.fans[item.dataKey] : '-';
              const modeVal = curvesData && curvesData[item.cfgKey] ? curvesData[item.cfgKey].mode : 0;
              const modeTxt = (modeVal == 1) ? 'PID' : 'Curve';
              fansContainer.append(`
                <div class="dash-card accent-sky">
                  <div class="dash-card-label">${item.label}</div>
                  <div class="dash-card-value compact">${rpm} RPM</div>
                  <div class="dash-card-sub">Mode: ${modeTxt}</div>
                </div>
              `);
            });
          }
        },
        error: function (error) {
          console.error('Error fetching data:', error);
          isOnline = false;
          renderOverview();
        }
      });
    }

    renderOverview();
    $.getJSON('/get-settings', function (d) { deviceSettings = d; renderOverview(); });
    $.getJSON('/get-rgb', function (d) { rgbData = d; renderOverview(); });
    $.getJSON('/get-curves', function (d) { curvesData = d; updateData(); });
    updateData();
    setInterval(updateData, 5000);
  }

  // --- Setup Page (setup.html) ---
  function initSetupPage() {
    loadWifiNetworks();

    $('#ssid').change(function () {
      const isOffline = $('#ssid :selected').text() === '-- Offline (AP) Mode --';
      $('#offline_mode').val(isOffline ? 'true' : 'false');
    });

    $('#wifi-form').submit(function (event) {
      event.preventDefault();
      $.ajax({
        url: '/save-settings',
        type: 'POST',
        data: $(this).serialize(),
        success: function () {
          if ($('#offline_mode').val() === 'true') {
            alert('WiFi setup was successful! Welcome to WaKu-ctl control panel.');
          } else {
            alert('WiFi setup was successful! Please check your router or look at the OLED screen of the controller to find the new IP address of WaKu-ctl.');
          }
          window.location.href = '/';
        },
        error: function (error) {
          alert('WiFi setup failed: ' + error.responseText);
        }
      });
    });
  }

  // --- RGB Page (rgb.html) ---
  function initRgbPage() {
    function copyRgbChannel(src, dst) {
      $('#mode_' + dst).val($('#mode_' + src).val());
      $('#num_leds_' + dst).val($('#num_leds_' + src).val());
      $('#num_leds_' + dst + '_val').text($('#num_leds_' + src).val());
      $('#start_color_' + dst).val($('#start_color_' + src).val());
      $('#end_color_' + dst).val($('#end_color_' + src).val());
      $('#speed_' + dst).val($('#speed_' + src).val());
      $('#speed_' + dst + '_val').text($('#speed_' + src).val());
    }

    function readLedForm(suffix) {
      return {
        speed: $('#speed_' + suffix).val(),
        mode: $('#mode_' + suffix).val(),
        start_color: parseInt($('#start_color_' + suffix).val().replace('#', ''), 16),
        end_color: parseInt($('#end_color_' + suffix).val().replace('#', ''), 16),
        num_leds: $('#num_leds_' + suffix).val()
      };
    }

    $.ajax({
      url: '/get-rgb',
      type: 'GET',
      dataType: 'json',
      success: function (data) {
        $.each(data, function (index, valObj) {
          const ledId = index.toLowerCase();
          $.each(valObj, function (name, value) {
            const val = name.includes('color') ? toHexColorString(value) : value;
            $('#' + name + '_' + ledId).val(val);
            if ($('#' + name + '_' + ledId + '_val').length) {
              $('#' + name + '_' + ledId + '_val').text(val);
            }
          });
        });
      }
    });

    $('#rgb-form').submit(function (event) {
      event.preventDefault();
      $.ajax({
        url: '/save-rgb',
        type: 'POST',
        data: {
          LED_0: JSON.stringify(readLedForm('led_0')),
          LED_1: JSON.stringify(readLedForm('led_1'))
        },
        success: function () {
          alert('Colors saved successfully!');
        },
        error: function (error) {
          alert('Error saving colors: ' + error.responseText);
        }
      });
    });

    ['led_0', 'led_1'].forEach(function (id) {
      $('#num_leds_' + id).on('input', function () {
        $('#num_leds_' + id + '_val').text($(this).val());
      });
      $('#speed_' + id).on('input', function () {
        $('#speed_' + id + '_val').text($(this).val());
      });
    });

    $('#copy-to-2').click(function () { copyRgbChannel('led_0', 'led_1'); });
    $('#copy-to-1').click(function () { copyRgbChannel('led_1', 'led_0'); });
  }

  // --- Settings Page (settings.html) ---
  function initSettingsPage() {
    function toggleMQTTElements() {
      const readonly = !$('#mqtt_enable').is(':checked');
      $('#mqtt_broker, #mqtt_topic, #mqtt_username, #mqtt_password, #mqtt_port, #tel_itv')
        .prop('readonly', readonly);
    }

    function checkSaveButtonStatus() {
      const options = $('#ssid').find('option');
      const scanning = options.length === 1 && options.first().text() === 'Scanning your WiFi networks, please wait..';
      $('#save-btn').prop('disabled', scanning);
      $('#save-disabled-info').toggle(scanning);
    }

    toggleMQTTElements();
    checkSaveButtonStatus();

    loadWifiNetworks(function () {
      checkSaveButtonStatus();
      $.ajax({
        url: '/get-settings',
        type: 'GET',
        dataType: 'json',
        success: function (data) {
          $('#hostname').val(data.hostname);
          $('#ssid').val(data.ssid).change();
          $('#password').val(data.password);
          $('#offline_mode').val(data.offline_mode);
          $('#units').val(data.units);
          $('#mqtt_enable').prop('checked', !!data.mqtt_enable);
          $('#mqtt_broker').val(data.mqtt_broker);
          $('#mqtt_username').val(data.mqtt_username);
          $('#mqtt_password').val(data.mqtt_password);
          $('#mqtt_topic').val(data.mqtt_topic);
          $('#mqtt_port').val(data.mqtt_port);
          $('#tel_itv').val(data.tel_itv);
          $('#fan_passthrough').val(data.fan_passthrough);
          $('#screen_rotation_check').prop('checked', data.screen_rotation == 2);
          $('#screen_rotation').val(data.screen_rotation);
          $('#current_screen').val(data.current_screen);
          toggleMQTTElements();
        }
      });
    });

    $('#ssid').change(function () {
      if ($('#ssid :selected').text() === '-- Offline (AP) Mode --') {
        $('#offline_mode').val('true');
        $('#mqtt_enable').attr('disabled', true).prop('checked', false);
        $('#mqtt_broker').prop('readonly', true);
      } else {
        $('#offline_mode').val('false');
        $('#mqtt_enable').removeAttr('disabled');
        $('#mqtt_broker').prop('readonly', false);
      }
    });

    $('#reset').click(function () {
      if (confirm('Are you sure you want to factory reset the device?')) {
        $.ajax({
          url: '/clear-settings',
          type: 'GET',
          dataType: 'json',
          success: function () {
            alert("Device was reset to factory settings! Please wait while the device is restarting. Check whether you are reconnected to controller's WiFi (WaKu-ctl).");
            window.location.href = '/';
          }
        });
      }
    });

    $('#backup').click(function () {
      window.location.href = '/backup';
    });

    $('#restore_btn').click(function () {
      $('#restore_file').click();
    });

    $('#restore_file').change(function (e) {
      const file = e.target.files[0];
      if (!file) return;

      const reader = new FileReader();
      reader.onload = function (ev) {
        const contents = ev.target.result;
        try {
          JSON.parse(contents);
        } catch (err) {
          alert('Invalid JSON file!');
          return;
        }

        if (confirm('Are you sure you want to restore settings from this backup? The device will restart.')) {
          $.ajax({
            url: '/restore',
            type: 'POST',
            data: { config: contents },
            success: function () {
              alert('Backup restored successfully! The device is restarting.');
              window.location.href = '/';
            },
            error: function (xhr) {
              alert('Restore failed: ' + xhr.responseText);
            }
          });
        }
      };
      reader.readAsText(file);
      $('#restore_file').val('');
    });

    $('#mqtt_enable').click(toggleMQTTElements);

    $('#screen_rotation_check').change(function () {
      $('#screen_rotation').val(this.checked ? '2' : '0');
    });

    $('#wifi-form').submit(function (event) {
      event.preventDefault();
      if ($('#save-btn').prop('disabled')) return false;

      $.ajax({
        url: '/save-settings',
        type: 'POST',
        data: $(this).serialize(),
        success: function () {
          if ($('#offline_mode').val() === 'true') {
            alert("Settings were saved! Please wait while the device is restarting. Check whether you are reconnected to controller's WiFi (WaKu-ctl).");
          } else {
            alert('Settings were saved! Please wait while the device is restarting. Check your router to find the IP address of the WaKu controller.');
          }
        },
        error: function (error) {
          alert('WiFi setup failed: ' + error.responseText);
        }
      });
    });

    $('#current_screen').change(function () {
      const val = $(this).val();
      $.ajax({
        url: '/set-screen?val=' + val,
        type: 'GET',
        success: function () {
          console.log('Screen changed to ' + val);
        },
        error: function (error) {
          console.log('Failed to change screen: ' + error.responseText);
        }
      });
    });
  }

  // --- Fans & Curves Page (fans.html) ---
  function initFansPage() {
    var fanDataMap = {};
    var availableSensors = [];
    var globalUnits = 'C';
    const fanKeys = ['FAN_0', 'FAN_1', 'FAN_2', 'FAN_3'];

    $.ajax({
      url: '/get-sensors',
      type: 'GET',
      dataType: 'json',
      success: function (sensors) {
        availableSensors = sensors.sensors || [];
        $.ajax({
          url: '/get-curves',
          type: 'GET',
          dataType: 'json',
          success: function (data) {
            fanDataMap = data || {};
            for (const key in fanDataMap) {
              if (Object.prototype.hasOwnProperty.call(fanDataMap, key)) {
                globalUnits = fanDataMap[key].units || 'C';
                (fanDataMap[key].curves || []).forEach(function (point, index) {
                  fanDataMap[key].curves[index].temp = parseInt(point.temp, 10);
                  fanDataMap[key].curves[index].fan = parseInt(point.fan, 10);
                });
              }
            }
            for (const key in fanDataMap) {
              if (Object.prototype.hasOwnProperty.call(fanDataMap, key)) {
                createChart(key, fanDataMap[key]);
              }
            }
          }
        });
      }
    });

    $('#fan-curves').submit(function (event) {
      event.preventDefault();
      fanKeys.forEach(function (key) {
        const fd = fanDataMap[key];
        if (!fd) return;
        fd.sensor = $('#sensor_id-' + key).val();
        fd.min_duty = Math.round($('#min_duty-' + key).val() * 2.55);
        fd.max_duty = Math.round($('#max_duty-' + key).val() * 2.55);
        fd.temp_th = $('#temp_th-' + key).val();
        fd.duty_th = $('#duty_th-' + key).val();
        fd.sud_dur = $('#step-' + key).val();
        fd.halt_on = $('#halt_on-' + key).val();
        fd.pid_kp = $('#pid_kp-' + key).val();
        fd.pid_kd = $('#pid_kd-' + key).val();
        fd.pid_ki = $('#pid_ki-' + key).val();
        const spVal = $('#pid_setpoint-' + key).val();
        fd.pid_setpoint = (globalUnits === 'F') ? (spVal - 32) * (5 / 9) : spVal;
        $('#' + key).val(JSON.stringify(fd));
      });

      $.ajax({
        url: '/save-curves',
        type: 'POST',
        data: $(this).serialize(),
        success: function () {
          alert('Fans & Temperatures saved successfully!');
        },
        error: function (error) {
          alert('Fans & Temperatures saving failed: ' + error.responseText);
        }
      });
      return false;
    });

    function calculateContainment(data, index, svg, scaleX, scaleY) {
      const pos = svg.position();
      const h = svg.height();
      const w = svg.width();
      if (index === 0 && data.length !== 1) {
        return [
          pos.left - 4,
          pos.top + h - scaleY(data[index + 1].fan) - 4,
          pos.left + scaleX(data[index + 1].temp) - 4,
          pos.top + h - 4
        ];
      } else if (index === data.length - 1) {
        return [
          pos.left + scaleX(data[index - 1].temp) - 4,
          pos.top - 4,
          pos.left + w - 4,
          pos.top + h - scaleY(data[index - 1].fan) - 4
        ];
      }
      return [
        pos.left + scaleX(data[index - 1].temp) - 4,
        pos.top + h - scaleY(data[index + 1].fan) - 4,
        pos.left + scaleX(data[index + 1].temp) - 4,
        pos.top + h - scaleY(data[index - 1].fan) - 4
      ];
    }

    function resetContainment(key, data, svg, scaleX, scaleY) {
      data.forEach(function (_, index) {
        const containment = calculateContainment(data, index, svg, scaleX, scaleY);
        $(`#draggable-dot-${key}-${index}`).draggable('option', 'containment', containment);
      });
    }

    function createChart(key, fanData) {
      const data = fanData.curves;
      const activeSensor = fanData.sensor;
      const activeTempTh = fanData.temp_th;
      const activeDutyTh = fanData.duty_th;
      const activeSudDur = fanData.sud_dur;
      const haltOn = fanData.halt_on;
      const units = fanData.units || 'C';
      const mode = fanData.mode;

      const pidKp = (fanData.pid_kp !== undefined && fanData.pid_kp !== null && fanData.pid_kp !== '') ? parseFloat(fanData.pid_kp) : 1.6;
      const pidKi = (fanData.pid_ki !== undefined && fanData.pid_ki !== null && fanData.pid_ki !== '') ? parseFloat(fanData.pid_ki) : 1.8;
      const pidKd = (fanData.pid_kd !== undefined && fanData.pid_kd !== null && fanData.pid_kd !== '') ? parseFloat(fanData.pid_kd) : 0.1;
      const minDuty = fanData.min_duty !== undefined ? Math.round(fanData.min_duty / 2.55) : 20;
      const maxDuty = fanData.max_duty !== undefined ? Math.round(fanData.max_duty / 2.55) : 100;
      let pidSetpoint = fanData.pid_setpoint;
      if (units === 'F') {
        pidSetpoint = (pidSetpoint * (9 / 5)) + 32;
      }

      const fanContainer = $('<div>').addClass('fan-container').attr('id', `fan-container-${key}`);
      $('#charts').append(fanContainer);

      const fanLabelOverride = (key === 'FAN_0') ? 'FAN_PUMP' : key;

      const copyContainer = $('<div style="border: 1px dotted; border-top: 0px; padding: 10px;"></div>');
      const copyLabel = $('<label style="display: inline">Copy from: </label>');
      const copySelect = $(`<select style="margin: 0; padding: 4px;" id="copy-from-${key}"><option value="">-- Select Fan --</option></select>`);
      fanKeys.forEach(function (fKey) {
        if (fKey !== key) {
          copySelect.append($('<option>', { value: fKey, text: fKey === 'FAN_0' ? 'FAN_PUMP' : fKey }));
        }
      });

      const copyBtn = $('<button type="button" style="margin-left: 5px; padding: 2px 8px;">Copy</button>');
      copyBtn.click(function () {
        const srcKey = copySelect.val();
        if (!srcKey) return;
        if (confirm(`Copy configuration from ${srcKey} to ${key}? This will overwrite current settings for ${key}.`)) {
          fanDataMap[key] = JSON.parse(JSON.stringify(fanDataMap[srcKey]));
          $('#charts').empty();
          for (const k in fanDataMap) {
            if (Object.prototype.hasOwnProperty.call(fanDataMap, k)) {
              createChart(k, fanDataMap[k]);
            }
          }
        }
      });
      copyContainer.append(copyLabel).append(copySelect).append(copyBtn);

      const tabsContainer = $(`
        <div id="tabs-${key}" class="tabs">
          <ul>
            <li><a href="#tab-curve-${key}" class="${mode == 0 ? 'active' : ''}">Temperature Curve Mode (${fanLabelOverride})</a></li>
            <li><a href="#tab-pid-${key}" class="${mode == 1 ? 'active' : ''}">PID Control Mode (${fanLabelOverride})</a></li>
          </ul>
          <div id="tab-curve-${key}" class="tab-content ${mode == 0 ? 'active' : ''}"></div>
          <div id="tab-pid-${key}" class="tab-content ${mode == 1 ? 'active' : ''}"></div>
        </div>
      `);
      fanDataMap[key].mode = mode;
      fanContainer.append(tabsContainer);

      $(`#tabs-${key} ul li a`).on('click', function (e) {
        e.preventDefault();
        const target = $(this).attr('href');
        fanDataMap[key].mode = target.includes('curve') ? 0 : 1;
        $(`#tabs-${key} ul li a`).removeClass('active');
        $(this).addClass('active');
        $(`#tabs-${key} .tab-content`).removeClass('active');
        $(target).addClass('active');
        if (target.includes('pid')) {
          setTimeout(function () { $(`#tab-pid-${key}`).trigger('redraw-pid'); }, 50);
        }
      });

      const controlsContainer = $('<div>').addClass('chart-controls-container form-grid').attr('id', `chart-controls-${key}`);
      const chartContainer = $('<div>').addClass('chart-container').attr('id', `chart-${key}`);
      chartContainer.append(`<h3 style="position: absolute; opacity: 30%; margin-inline: auto; width: fit-content; left:0; right:0; top: 50%; transform: translateY(-50%); user-select: none;">${fanLabelOverride}</h3>`);

      const svg = $('<svg width="100%" height="100%"></svg>').attr('id', `svg-${key}`).appendTo(chartContainer);

      const tempSrcLabel = $(`<label for="sensor_id-${key}">Temperature source:</label>`);
      const tempSrcSelect = $('<select style="bottom: 10px; right: 10px;"></select>').attr('id', `sensor_id-${key}`);
      for (const [idx, tSensor] of availableSensors.entries()) {
        tempSrcSelect.append($('<option>', { value: idx, text: tSensor, selected: activeSensor == idx }));
      }
      controlsContainer.append(tempSrcLabel, tempSrcSelect);

      const rpmLabel = $(`<label for="duty_th-${key}">Fan RPM alarm:</label>`);
      const rpmSelect = $('<select style="bottom: 10px; right: 100px;"></select>').attr('id', `duty_th-${key}`);
      rpmSelect.append($('<option>', { value: -1, text: 'No alarm', selected: activeDutyTh == -1 }));
      for (let r = 100; r <= 300; r += 50) {
        rpmSelect.append($('<option>', { value: r, text: '< ' + r + ' RPM', selected: activeDutyTh == r }));
      }
      controlsContainer.append(rpmLabel, rpmSelect);

      const tempLabel = $(`<label for="temp_th-${key}">Temperature alarm:</label>`);
      const tempSelect = $('<select style="bottom: 10px; right: 100px;"></select>').attr('id', `temp_th-${key}`);
      tempSelect.append($('<option>', { value: 999, text: 'No alarm', selected: activeTempTh == -1 }));
      for (let t = 30; t <= 60; t += 10) {
        const tt = (units === 'F') ? (t * 1.8 + 32) : t;
        tempSelect.append($('<option>', { value: t, text: '>= ' + tt + '°' + units, selected: activeTempTh == t }));
      }
      controlsContainer.append(tempLabel, tempSelect);

      const haltLabel = $(`<label for="halt_on-${key}">Halt PC on:</label>`);
      const haltSelect = $('<select style="bottom: 10px; right: 100px;"></select>').attr('id', `halt_on-${key}`);
      haltSelect.append($('<option>', { value: 0, text: 'No halt', selected: haltOn == 0 }));
      haltSelect.append($('<option>', { value: 1, text: 'Halt on fan speed alarm', selected: haltOn == 1 }));
      haltSelect.append($('<option>', { value: 2, text: 'Halt on temperature alarm', selected: haltOn == 2 }));
      haltSelect.append($('<option>', { value: 3, text: 'Halt on both', selected: haltOn == 3 }));
      controlsContainer.append(haltLabel, haltSelect);

      const stepLabel = $(`<label for="step-${key}">Step up/down duration:</label>`);
      const stepSelect = $('<select style="bottom: 10px; right: 100px;"></select>').attr('id', `step-${key}`);
      for (let s = 1; s <= 100; s += 1) {
        stepSelect.append($('<option>', { value: s, text: s + ' seconds', selected: activeSudDur == s }));
      }
      controlsContainer.append(stepLabel, stepSelect);
      controlsContainer.append('<hr style="grid-column: 1 / -1;">');

      $('#tab-curve-' + key).append(copyContainer, chartContainer);

      const pidControlsContainer = $(`
        <div class="pid-sim-widget" id="pid-sim-widget-${key}">
          <div class="pid-sim-section">
            <div class="pid-section-header">
              <div class="pid-section-title"><span class="pid-chevron">&#8964;</span> Controller parameters</div>
              <div class="pid-header-actions">
                <select class="pid-select-control" id="pid_presets-${key}" title="Choose tuning preset">
                  <option value="custom">Presets</option>
                  <option value="conservative">Conservative</option>
                  <option value="balanced">Balanced</option>
                  <option value="aggressive">Aggressive</option>
                  <option value="p-only">P only</option>
                </select>
              </div>
            </div>
            <div class="pid-slider-group">
              <div class="pid-slider-row">
                <span class="pid-slider-label" title="Proportional (Reaction Speed)">Kp</span>
                <div class="pid-slider-track-wrap"><input type="range" class="pid-slider" id="pid_kp_slider-${key}" min="0" max="5.0" step="0.01" value="${pidKp}"></div>
                <input type="number" class="pid-value-badge" id="pid_kp-${key}" step="0.01" min="0" max="10.0" value="${pidKp}">
              </div>
              <div class="pid-slider-row">
                <span class="pid-slider-label" title="Integral (Correction Strength)">Ki</span>
                <div class="pid-slider-track-wrap"><input type="range" class="pid-slider" id="pid_ki_slider-${key}" min="0" max="5.0" step="0.01" value="${pidKi}"></div>
                <input type="number" class="pid-value-badge" id="pid_ki-${key}" step="0.01" min="0" max="10.0" value="${pidKi}">
              </div>
              <div class="pid-slider-row">
                <span class="pid-slider-label" title="Derivative (Stability / Dampening)">Kd</span>
                <div class="pid-slider-track-wrap"><input type="range" class="pid-slider" id="pid_kd_slider-${key}" min="0" max="1.0" step="0.01" value="${pidKd}"></div>
                <input type="number" class="pid-value-badge" id="pid_kd-${key}" step="0.01" min="0" max="10.0" value="${pidKd}">
              </div>
            </div>
            <div class="pid-hardware-params">
              <div class="pid-hw-item">
                <label for="pid_setpoint-${key}">Target Temp (°${units}):</label>
                <input type="number" id="pid_setpoint-${key}" value="${pidSetpoint || 30}">
              </div>
              <div class="pid-hw-item">
                <label for="min_duty-${key}">Min Duty Cycle (%):</label>
                <input type="number" id="min_duty-${key}" step="1" value="${minDuty}" min="0" max="100">
              </div>
              <div class="pid-hw-item">
                <label for="max_duty-${key}">Max Duty Cycle (%):</label>
                <input type="number" id="max_duty-${key}" step="1" value="${maxDuty}" min="0" max="100">
              </div>
            </div>
          </div>
          <div class="pid-sim-section">
            <div class="pid-section-header">
              <div class="pid-section-title"><span class="pid-chevron">&#8964;</span> Output</div>
            </div>
            <div class="pid-canvas-container"><canvas id="pid_canvas-${key}" height="250"></canvas></div>
            <div class="pid-kpis">
              <div class="pid-kpi setpoint"><div class="pid-kpi-label">Setpoint</div><div class="pid-kpi-value" id="pid_kpi_setpoint-${key}">${pidSetpoint || 30} °${units}</div></div>
              <div class="pid-kpi current"><div class="pid-kpi-label">Current value</div><div class="pid-kpi-value" id="pid_kpi_current-${key}">0.0 °${units}</div></div>
              <div class="pid-kpi error"><div class="pid-kpi-label">Error</div><div class="pid-kpi-value" id="pid_kpi_error-${key}">0.0 °${units}</div></div>
              <div class="pid-kpi response"><div class="pid-kpi-label">Response time</div><div class="pid-kpi-value" id="pid_kpi_response-${key}">-</div></div>
            </div>
            <div class="pid-info-help">
              <strong>Kp (Reaction Speed):</strong> Proportional gain. How quickly the fan ramps up in response to temperature changes.<br/>
              <strong>Ki (Correction Strength):</strong> Integral gain. Eliminates persistent temperature error over time.<br/>
              <strong>Kd (Stability):</strong> Derivative gain. Dampens sudden surges to prevent overshoot and temperature hunting.
            </div>
          </div>
        </div>
      `);
      $('#tab-pid-' + key).append(pidControlsContainer);

      const pidPresets = {
        conservative: { kp: 1.2, ki: 1.2, kd: 0.08 },
        balanced: { kp: 1.6, ki: 1.8, kd: 0.10 },
        aggressive: { kp: 2.0, ki: 2.0, kd: 0.20 },
        'p-only': { kp: 1.2, ki: 0.0, kd: 0.00 }
      };

      function detectPreset(k, i, d) {
        for (const name in pidPresets) {
          const p = pidPresets[name];
          if (Math.abs(p.kp - k) < 0.02 && Math.abs(p.ki - i) < 0.02 && Math.abs(p.kd - d) < 0.015) {
            return name;
          }
        }
        return 'custom';
      }

      function renderPidSim() {
        const canvas = document.getElementById(`pid_canvas-${key}`);
        if (!canvas) return;
        const rect = canvas.getBoundingClientRect();
        const w = rect.width > 0 ? rect.width : (canvas.parentElement.clientWidth || 600);
        const h = 250;
        const dpr = window.devicePixelRatio || 1;
        if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
          canvas.width = Math.round(w * dpr);
          canvas.height = Math.round(h * dpr);
        }

        const ctx = canvas.getContext('2d');
        ctx.save();
        ctx.scale(dpr, dpr);
        ctx.fillStyle = '#ffffff';
        ctx.fillRect(0, 0, w, h);

        ctx.strokeStyle = '#f1f5f9';
        ctx.lineWidth = 1;
        for (let g = 1; g <= 5; g++) {
          const y = (h / 6) * g;
          ctx.beginPath();
          ctx.moveTo(0, y);
          ctx.lineTo(w, y);
          ctx.stroke();
        }

        ctx.strokeStyle = '#e2e8f0';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(0, h - 1);
        ctx.lineTo(w, h - 1);
        ctx.stroke();

        const kVal = parseFloat($(`#pid_kp-${key}`).val()) || 0;
        const iVal = parseFloat($(`#pid_ki-${key}`).val()) || 0;
        const dVal = parseFloat($(`#pid_kd-${key}`).val()) || 0;
        const targetSp = parseFloat($(`#pid_setpoint-${key}`).val()) || 30;

        const processK = 1.5;
        const processTimeConstant = 20;
        const processDelay = 5;
        const alpha = -Math.exp(-1 / processTimeConstant);
        const beta = processK * (1 + alpha);
        const totalSteps = 400;
        const stepChange = 50;
        const dt = 0.05;

        let curVal = 0;
        let lastIn = 0;
        let iTerm = 0;
        const outBuf = new Array(processDelay + 10).fill(0);
        const setpoints = [];
        const values = [];
        let respTime = 0;
        let respDetected = false;
        let lastSp = 0;
        let changeStep = 0;

        for (let s = 0; s < totalSteps; s++) {
          const sp = s < stepChange ? 0 : targetSp;
          if (sp !== lastSp) {
            changeStep = s;
            respDetected = false;
            lastSp = sp;
          }

          const err = sp - curVal;
          const pPart = kVal * err;
          const dPart = -dVal * ((curVal - lastIn) / dt);
          lastIn = curVal;

          iTerm += iVal * err * dt;
          const tot = pPart + iTerm + dPart;
          const maxOut = targetSp > 0 ? (targetSp / processK) * 2.0 : 100;
          const sat = Math.max(-maxOut, Math.min(maxOut, tot));

          iTerm += dt * 1.0 * (sat - tot);
          iTerm = Math.max(-1e6, Math.min(1e6, iTerm));

          outBuf.push(sat);
          if (outBuf.length > processDelay + 20) outBuf.shift();

          const delayed = outBuf.length > processDelay ? outBuf[outBuf.length - processDelay - 1] : 0;
          curVal = Math.max(0, delayed * beta - curVal * alpha);
          setpoints.push(sp);
          values.push(curVal);

          if (!respDetected && sp > 0 && Math.abs(curVal - sp) <= 0.02 * sp) {
            respTime = (s - changeStep) * dt;
            respDetected = true;
          }
        }

        const maxGraphVal = Math.max(targetSp * 1.35, 10);
        const stepX = w / (totalSteps - 1);
        const scaleY = h / maxGraphVal;

        ctx.strokeStyle = '#2563eb';
        ctx.lineWidth = 2.5;
        ctx.setLineDash([8, 4]);
        ctx.beginPath();
        for (let s = 0; s < totalSteps; s++) {
          const x = s * stepX;
          const y = h - setpoints[s] * scaleY;
          if (s === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();
        ctx.setLineDash([]);

        ctx.strokeStyle = '#16a34a';
        ctx.lineWidth = 2.5;
        ctx.beginPath();
        for (let s = 0; s < totalSteps; s++) {
          const x = s * stepX;
          const y = h - values[s] * scaleY;
          if (s === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();

        ctx.font = "600 13px -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif";
        ctx.fillStyle = '#2563eb';
        ctx.fillText(`--- Setpoint (${targetSp}°${units})`, 20, 26);
        ctx.fillStyle = '#16a34a';
        ctx.fillText('— Current value', 20, 48);

        ctx.font = "11px -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif";
        ctx.fillStyle = '#64748b';
        ctx.fillText('Total time: 20.0s', 20, h - 12);
        ctx.restore();

        const finalVal = values[values.length - 1];
        const finalErr = finalVal - targetSp;
        $(`#pid_kpi_setpoint-${key}`).text(`${targetSp} °${units}`);
        $(`#pid_kpi_current-${key}`).text(`${finalVal.toFixed(1)} °${units}`);
        const errStr = (finalErr >= 0 ? '+' : '') + finalErr.toFixed(1);
        $(`#pid_kpi_error-${key}`).text((errStr === '+0.0' || errStr === '-0.0' ? '-0.0' : errStr) + ` °${units}`);
        $(`#pid_kpi_response-${key}`).text(respDetected ? respTime.toFixed(2) + ' s' : '> 20 s');
      }

      function updatePresetFromInputs() {
        const k = parseFloat($(`#pid_kp-${key}`).val()) || 0;
        const i = parseFloat($(`#pid_ki-${key}`).val()) || 0;
        const d = parseFloat($(`#pid_kd-${key}`).val()) || 0;
        $(`#pid_presets-${key}`).val(detectPreset(k, i, d));
        renderPidSim();
      }

      $(`#pid_presets-${key}`).on('change', function () {
        const p = pidPresets[$(this).val()];
        if (p) {
          $(`#pid_kp-${key}`).val(p.kp.toFixed(2));
          $(`#pid_kp_slider-${key}`).val(p.kp);
          $(`#pid_ki-${key}`).val(p.ki.toFixed(2));
          $(`#pid_ki_slider-${key}`).val(p.ki);
          $(`#pid_kd-${key}`).val(p.kd.toFixed(2));
          $(`#pid_kd_slider-${key}`).val(p.kd);
          renderPidSim();
        }
      });

      ['kp', 'ki', 'kd'].forEach(function (param) {
        $(`#pid_${param}_slider-${key}`).on('input', function () {
          $(`#pid_${param}-${key}`).val(parseFloat($(this).val()).toFixed(2));
          updatePresetFromInputs();
        });
        $(`#pid_${param}-${key}`).on('input change', function () {
          $(`#pid_${param}_slider-${key}`).val($(this).val());
          updatePresetFromInputs();
        });
      });

      $(`#pid_setpoint-${key}`).on('input change', renderPidSim);
      $(`#pid_presets-${key}`).val(detectPreset(pidKp, pidKi, pidKd));
      setTimeout(renderPidSim, 60);

      $(`#tab-pid-${key}`).on('redraw-pid', renderPidSim);
      $(window).on('resize', function () {
        if ($(`#tab-pid-${key}`).hasClass('active')) renderPidSim();
      });

      fanContainer.append(controlsContainer);

      for (let i = 0; i <= 10; i++) {
        const vLine = document.createElementNS('http://www.w3.org/2000/svg', 'line');
        vLine.setAttribute('x1', i * svg.width() / 10);
        vLine.setAttribute('y1', '0');
        vLine.setAttribute('x2', i * svg.width() / 10);
        vLine.setAttribute('y2', svg.height());
        vLine.setAttribute('stroke', '#cccccc');
        svg.append(vLine);

        const hLine = document.createElementNS('http://www.w3.org/2000/svg', 'line');
        hLine.setAttribute('x1', '0');
        hLine.setAttribute('y1', i * svg.height() / 10);
        hLine.setAttribute('x2', svg.width());
        hLine.setAttribute('y2', i * svg.height() / 10);
        hLine.setAttribute('stroke', '#cccccc');
        svg.append(hLine);

        const xText = document.createElementNS('http://www.w3.org/2000/svg', 'text');
        xText.setAttribute('x', i * (svg.width() / 10) - 2);
        xText.setAttribute('y', svg.height() - 2);
        xText.setAttribute('font-size', '8px');
        xText.setAttribute('text-anchor', 'end');
        let xVal = i * 10;
        if (units === 'F') xVal = xVal * 1.8 + 32;
        xText.textContent = xVal + ' °' + units;
        svg.append(xText);

        const yText = document.createElementNS('http://www.w3.org/2000/svg', 'text');
        yText.setAttribute('x', 2);
        yText.setAttribute('y', i * (svg.height() / 10) + 8);
        yText.setAttribute('font-size', '8px');
        yText.setAttribute('text-anchor', 'start');
        yText.textContent = (100 - i * 10) + '%';
        svg.append(yText);
      }

      const scaleX = (temp) => (temp / 100) * chartContainer.width();
      const scaleY = (fan) => (fan / 255) * chartContainer.height();
      const unscaleX = (temp) => (temp / chartContainer.width()) * 100;
      const unscaleY = (fan) => (fan / chartContainer.height()) * 255;

      data.forEach(function (point, index) {
        const line = document.createElementNS('http://www.w3.org/2000/svg', 'line');
        line.setAttribute('id', `line-${key}-${index}`);
        line.setAttribute('stroke', index === 0 && data.length !== 1 ? 'green' : 'black');

        if (index === 0 && data.length !== 1) {
          line.setAttribute('x1', '0');
          line.setAttribute('y1', chartContainer.height());
        } else {
          line.setAttribute('x1', scaleX(data[index - 1].temp));
          line.setAttribute('y1', chartContainer.height() - scaleY(data[index - 1].fan));
        }
        line.setAttribute('x2', scaleX(point.temp));
        line.setAttribute('y2', chartContainer.height() - scaleY(point.fan));
        svg.append(line);

        if (index === data.length - 1) {
          const fLine = document.createElementNS('http://www.w3.org/2000/svg', 'line');
          fLine.setAttribute('id', `line-${key}-f`);
          fLine.setAttribute('x1', scaleX(data[index].temp));
          fLine.setAttribute('y1', chartContainer.height() - scaleY(data[index].fan));
          fLine.setAttribute('x2', chartContainer.width());
          fLine.setAttribute('y2', 0);
          fLine.setAttribute('stroke', 'red');
          svg.append(fLine);
        }

        const dot = $(`<div id="draggable-dot-${key}-${index}">`)
          .addClass('dot')
          .css({
            left: scaleX(point.temp) - 4 + 'px',
            bottom: scaleY(point.fan) - 4 + 'px'
          })
          .appendTo(chartContainer)
          .draggable({
            containment: calculateContainment(data, index, svg, scaleX, scaleY),
            drag: function (_, ui) {
              const updatedTemp = unscaleX(ui.position.left + 4);
              const updatedFan = unscaleY(svg.height() - ui.position.top - 4);
              point.temp = updatedTemp < 0 ? 0 : updatedTemp;
              point.fan = updatedFan < 0 ? 0 : updatedFan;

              const l1 = $(`#line-${key}-${index}`)[0];
              l1.setAttribute('x2', ui.position.left + 4);
              l1.setAttribute('y2', ui.position.top + 4);

              if (index < data.length - 1) {
                const l2 = $(`#line-${key}-${index + 1}`)[0];
                l2.setAttribute('x1', ui.position.left + 4);
                l2.setAttribute('y1', ui.position.top + 4);
              } else {
                const lf = $(`#line-${key}-f`)[0];
                lf.setAttribute('x1', ui.position.left + 4);
                lf.setAttribute('y1', ui.position.top + 4);
              }

              let curDeg = Math.floor(data[index].temp);
              if (units === 'F') curDeg = curDeg * 1.8 + 32;
              $(`#draggable-dot-info-${key}-${index}`).html(
                curDeg + ' &deg' + units + ' at ' + Math.floor(data[index].fan / 255 * 100) + '% fan'
              );
            },
            start: function () {
              $(`#draggable-dot-info-${key}-${index}`).show();
            },
            stop: function () {
              $(`#draggable-dot-info-${key}-${index}`).hide();
              resetContainment(key, data, svg, scaleX, scaleY);
            }
          });

        $(`<div id="draggable-dot-info-${key}-${index}">`)
          .addClass('dot-info')
          .html(Math.floor(data[index].temp) + '&degC at ' + Math.floor(data[index].fan / 255 * 100) + '% fan')
          .hide()
          .appendTo(dot);
      });
    }
  }

  // --- Bootstrap active page ---
  $(document).ready(function () {
    if ($('#temps-container').length) {
      initIndexPage();
    } else if ($('#fan-curves').length) {
      initFansPage();
    } else if ($('#rgb-form').length) {
      initRgbPage();
    } else if ($('#mqtt_enable').length) {
      initSettingsPage();
    } else if ($('#wifi-form').length) {
      initSetupPage();
    }
  });
})(jQuery);
