// Visor web - tabla de ejecuciones con DataTables y modal de detalle.
(function () {
  'use strict';

  // Configuracion

  var qs = new URLSearchParams(window.location.search);
  var API_OVERRIDE = qs.get('api');
  var API_BASE = API_OVERRIDE
    ? API_OVERRIDE.replace(/\/$/, '')
    : new URL('./api', window.location.href).toString().replace(/\/$/, '');

  var AUTOREFRESH_MS = 30000;
  var DT_LANG_URL = 'https://cdn.datatables.net/plug-ins/2.1.8/i18n/es-ES.json';

  // Utilidades

  function debounce(fn, ms) {
    var t = null;
    return function () {
      var args = arguments, self = this;
      if (t) clearTimeout(t);
      t = setTimeout(function () { fn.apply(self, args); }, ms);
    };
  }

  function showError(msg) {
    var el = document.getElementById('error-banner');
    el.textContent = msg;
    el.hidden = false;
  }

  function clearError() {
    var el = document.getElementById('error-banner');
    el.hidden = true;
    el.textContent = '';
  }

  function toIsoZ(localVal) {
    // <input type="datetime-local"> da "2026-05-11T08:14" sin zona, lo paso a UTC.
    if (!localVal) return '';
    var d = new Date(localVal);
    if (Number.isNaN(d.getTime())) return '';
    return d.toISOString();
  }

  // Filtros actuales del formulario

  function currentFilters() {
    return {
      usuario: document.getElementById('f-usuario').value.trim(),
      fase:    document.getElementById('f-fase').value,
      from:    toIsoZ(document.getElementById('f-from').value),
      to:      toIsoZ(document.getElementById('f-to').value)
    };
  }

  // Traduccion DataTables -> query string de la API

  var SORT_COL_MAP = [
    'id', 'ts_servidor', 'ts_cliente', 'usuario', 'fase', 'duracion_ms'
    // 6 = ip_cliente (no sortable), 7 = acciones (no sortable)
  ];

  function buildQuery(dtParams, filters) {
    var sortCol = 'ts_servidor', sortDir = 'desc';
    if (dtParams.order && dtParams.order.length > 0) {
      var col = dtParams.order[0].column;
      sortCol = SORT_COL_MAP[col] || 'ts_servidor';
      sortDir = (dtParams.order[0].dir === 'asc') ? 'asc' : 'desc';
    }
    var page = Math.floor((dtParams.start || 0) / (dtParams.length || 50)) + 1;

    var q = new URLSearchParams({
      page: String(page),
      page_size: String(dtParams.length || 50),
      sort: sortCol + ':' + sortDir
    });
    if (filters.usuario) q.set('usuario', filters.usuario);
    if (filters.fase)    q.set('fase',    filters.fase);
    if (filters.from)    q.set('from',    filters.from);
    if (filters.to)      q.set('to',      filters.to);
    return q.toString();
  }

  // Render de celdas de la tabla

  function renderTs(iso) {
    return PL2Render.fmtTs(iso);
  }

  function renderFaseCell(fase) {
    return PL2Render.phaseBadge(fase);
  }

  function renderDuration(ms) {
    if (ms === null || ms === undefined) return '-';
    return PL2Render.fmtNumber(ms) + ' ms';
  }

  function renderIp(ip) {
    if (!ip) return '-';
    return '<code class="ip">' + PL2Render.escapeHtml(ip) + '</code>';
  }

  function renderActions(_data, _type, row) {
    return '<button type="button" class="btn-detail" data-id="' +
      PL2Render.escapeHtml(row.id) + '">Ver detalle</button>';
  }

  // Inicializacion de DataTables

  var dt = null;
  var autorefreshTimer = null;

  function initTable() {
    dt = $('#ejecuciones').DataTable({
      serverSide: true,
      processing: true,
      searching: false,
      autoWidth: false,
      order: [[1, 'desc']],
      pageLength: 50,
      lengthMenu: [25, 50, 100, 200],
      language: { url: DT_LANG_URL },
      ajax: function (dtParams, callback) {
        var url = API_BASE + '/ejecuciones?' + buildQuery(dtParams, currentFilters());
        fetch(url, { headers: { 'Accept': 'application/json' } })
          .then(function (r) {
            if (!r.ok) throw new Error('HTTP ' + r.status);
            return r.json();
          })
          .then(function (page) {
            clearError();
            callback({
              draw: dtParams.draw,
              recordsTotal: page.total,
              recordsFiltered: page.total,
              data: page.items
            });
          })
          .catch(function (err) {
            showError('Error al cargar /api/ejecuciones: ' + err.message);
            callback({
              draw: dtParams.draw,
              recordsTotal: 0,
              recordsFiltered: 0,
              data: []
            });
          });
      },
      columns: [
        { data: 'id', width: '60px' },
        { data: 'ts_servidor', render: renderTs, width: '170px' },
        { data: 'ts_cliente', render: renderTs, width: '170px' },
        { data: 'usuario' },
        { data: 'fase', render: renderFaseCell, width: '90px' },
        { data: 'duracion_ms', render: renderDuration, className: 'num', width: '90px' },
        { data: 'ip_cliente', render: renderIp, orderable: false, width: '110px' },
        { data: null, render: renderActions, orderable: false, searchable: false, width: '110px' }
      ]
    });
  }

  // Modal de detalle

  function openModalFor(id) {
    fetch(API_BASE + '/ejecuciones/' + encodeURIComponent(id))
      .then(function (r) {
        if (!r.ok) throw new Error('HTTP ' + r.status);
        return r.json();
      })
      .then(function (ejec) {
        document.getElementById('modal-title').textContent =
          'Detalle de ejecucion #' + ejec.id;

        var subtitle = document.getElementById('modal-subtitle');
        subtitle.innerHTML =
          PL2Render.phaseBadge(ejec.fase) +
          ' &middot; <strong>' + PL2Render.escapeHtml(ejec.usuario) + '</strong>' +
          ' &middot; ' + PL2Render.fmtTs(ejec.ts_servidor);

        var rendered = PL2Render.renderRun(ejec);
        document.getElementById('modal-params').innerHTML  = rendered.paramsHtml;
        document.getElementById('modal-results').innerHTML = rendered.resultsHtml;

        var modal = document.getElementById('ejec-modal');
        modal.showModal();
      })
      .catch(function (err) {
        showError('Error al abrir detalle: ' + err.message);
      });
  }

  function closeModal() {
    var modal = document.getElementById('ejec-modal');
    if (modal.open) modal.close();
  }

  // Eventos

  function onFiltersChanged(resetPage) {
    if (!dt) return;
    dt.ajax.reload(null, !!resetPage);
  }

  function setupListeners() {
    var debouncedReload = debounce(function () { onFiltersChanged(true); }, 300);

    document.getElementById('f-usuario').addEventListener('input', debouncedReload);
    document.getElementById('f-fase').addEventListener('change',  function () { onFiltersChanged(true); });
    document.getElementById('f-from').addEventListener('change',  function () { onFiltersChanged(true); });
    document.getElementById('f-to').addEventListener('change',    function () { onFiltersChanged(true); });

    document.getElementById('btn-refresh').addEventListener('click', function () {
      onFiltersChanged(false);
    });

    document.getElementById('f-autorefresh').addEventListener('change', function (e) {
      if (e.target.checked) {
        autorefreshTimer = setInterval(function () { onFiltersChanged(false); }, AUTOREFRESH_MS);
      } else if (autorefreshTimer) {
        clearInterval(autorefreshTimer);
        autorefreshTimer = null;
      }
    });

    document.querySelector('#ejecuciones').addEventListener('click', function (e) {
      var btn = e.target.closest('.btn-detail');
      if (!btn) return;
      var id = btn.getAttribute('data-id');
      if (id) openModalFor(id);
    });

    document.getElementById('modal-close').addEventListener('click', closeModal);
    document.getElementById('modal-close-btn').addEventListener('click', closeModal);
  }

  // Arranque

  document.addEventListener('DOMContentLoaded', function () {
    initTable();
    setupListeners();
  });
})();
