// Visor web - utilidades para pintar parametros y resultados de cada fase.
(function (global) {
  'use strict';

  // -------------------- utilidades comunes --------------------

  function escapeHtml(s) {
    if (s === null || s === undefined) return '';
    return String(s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  var NF = new Intl.NumberFormat('es-ES');
  function fmtNumber(n) {
    if (n === null || n === undefined || Number.isNaN(n)) return '-';
    return NF.format(n);
  }

  function fmtTs(iso) {
    if (!iso) return '-';
    var d = new Date(iso);
    if (Number.isNaN(d.getTime())) return escapeHtml(iso);
    return d.toLocaleString('es-ES', {
      year: 'numeric', month: '2-digit', day: '2-digit',
      hour: '2-digit', minute: '2-digit', second: '2-digit'
    });
  }

  var PHASE_LABEL = {
    fase_01: 'Fase 01',
    fase_02: 'Fase 02',
    fase_03: 'Fase 03',
    fase_04: 'Fase 04'
  };

  function phaseBadge(phase) {
    var label = PHASE_LABEL[phase] || phase;
    return '<span class="badge badge-' + escapeHtml(phase) + '">' + escapeHtml(label) + '</span>';
  }

  function row(label, value) {
    return '<tr><th scope="row">' + escapeHtml(label) + '</th><td>' + value + '</td></tr>';
  }

  function paramsTable(rows) {
    return '<table class="kv"><tbody>' + rows.join('') + '</tbody></table>';
  }

  function truncadoBadge(truncado) {
    if (truncado) return '<span class="badge badge-warn">Truncado</span>';
    return '<span class="badge badge-ok">Completo</span>';
  }

  // -------------------- fase 01 --------------------

  function renderParamsFase01(p) {
    var tipoLabel = (p.tipo_salida === 1) ? 'Retraso (+1)'
                  : (p.tipo_salida === -1) ? 'Adelanto (-1)'
                  : String(p.tipo_salida);
    return paramsTable([
      row('tipo_salida', escapeHtml(tipoLabel)),
      row('umbral_minutos', fmtNumber(p.umbral_minutos) + ' min')
    ]);
  }

  function renderResultsFase01(r) {
    var muestras = Array.isArray(r.muestras) ? r.muestras : [];
    var head =
      '<div class="result-summary">' +
        '<span><strong>Registros totales:</strong> ' + fmtNumber(r.registros_total) + '</span>' +
        truncadoBadge(!!r.truncado) +
        '<span><strong>Muestras enviadas:</strong> ' + fmtNumber(muestras.length) + '</span>' +
      '</div>';

    if (muestras.length === 0) {
      return head + '<p class="muted">Sin muestras.</p>';
    }

    var rows = muestras.map(function (m) {
      return '<tr>' +
        '<td>' + fmtNumber(m.hilo_id) + '</td>' +
        '<td class="num">' + fmtNumber(m.retraso_minutos) + '</td>' +
      '</tr>';
    }).join('');

    return head +
      '<div class="scroll-y">' +
        '<table class="data">' +
          '<thead><tr><th>hilo_id</th><th>retraso (min)</th></tr></thead>' +
          '<tbody>' + rows + '</tbody>' +
        '</table>' +
      '</div>';
  }

  // -------------------- fase 02 --------------------

  function renderParamsFase02(p) {
    var tipoLabel = (p.tipo_llegada === 1) ? 'Retraso (+1)'
                  : (p.tipo_llegada === -1) ? 'Adelanto (-1)'
                  : String(p.tipo_llegada);
    return paramsTable([
      row('tipo_llegada', escapeHtml(tipoLabel)),
      row('umbral_minutos', fmtNumber(p.umbral_minutos) + ' min')
    ]);
  }

  function renderResultsFase02(r) {
    var muestras = Array.isArray(r.muestras) ? r.muestras : [];
    var head =
      '<div class="result-summary">' +
        '<span><strong>Aviones totales:</strong> ' + fmtNumber(r.aviones_total) + '</span>' +
        truncadoBadge(!!r.truncado) +
        '<span><strong>Muestras enviadas:</strong> ' + fmtNumber(muestras.length) + '</span>' +
      '</div>';

    if (muestras.length === 0) {
      return head + '<p class="muted">Sin muestras.</p>';
    }

    var rows = muestras.map(function (m) {
      var mat = String(m.matricula || '');
      var matClass = mat.indexOf('UNKN_') === 0 ? 'mat unkn' : 'mat';
      return '<tr>' +
        '<td><code class="' + matClass + '">' + escapeHtml(mat) + '</code></td>' +
        '<td class="num">' + fmtNumber(m.retraso_minutos) + '</td>' +
      '</tr>';
    }).join('');

    return head +
      '<div class="scroll-y">' +
        '<table class="data">' +
          '<thead><tr><th>matricula</th><th>retraso (min)</th></tr></thead>' +
          '<tbody>' + rows + '</tbody>' +
        '</table>' +
      '</div>';
  }

  // -------------------- fase 03 --------------------

  function renderParamsFase03(p) {
    return paramsTable([
      row('columna', '<code>' + escapeHtml(p.columna) + '</code>'),
      row('operacion', '<code>' + escapeHtml(p.operacion) + '</code>')
    ]);
  }

  function renderResultsFase03(r) {
    var coinciden = !!r.coinciden;
    var headerClass = coinciden ? 'status-ok' : 'status-warn';
    var headerText = coinciden
      ? 'Los 4 valores coinciden ✓'
      : 'Divergencia detectada entre variantes';

    var variantes = [
      ['simple',     r.valor_simple],
      ['basica',     r.valor_basica],
      ['intermedia', r.valor_intermedia],
      ['reduccion',  r.valor_reduccion]
    ];

    var rows = variantes.map(function (v) {
      return '<tr><th scope="row">' + escapeHtml(v[0]) + '</th>' +
             '<td class="num">' + fmtNumber(v[1]) + '</td></tr>';
    }).join('');

    return '<p class="' + headerClass + '">' + headerText + '</p>' +
      '<table class="data">' +
        '<thead><tr><th>variante</th><th>valor</th></tr></thead>' +
        '<tbody>' + rows + '</tbody>' +
      '</table>';
  }

  // -------------------- fase 04 --------------------

  function renderParamsFase04(p) {
    return paramsTable([
      row('tipo_aero', '<code>' + escapeHtml(p.tipo_aero) + '</code>'),
      row('umbral_min_vuelos', fmtNumber(p.umbral_min_vuelos))
    ]);
  }

  function renderResultsFase04(r) {
    var ranking = Array.isArray(r.ranking) ? r.ranking : [];
    var head =
      '<div class="result-summary">' +
        '<span><strong>Aeropuertos unicos:</strong> ' + fmtNumber(r.aeropuertos_unicos_total) + '</span>' +
        '<span><strong>Sobre el umbral:</strong> ' + fmtNumber(r.aeropuertos_filtrados) + '</span>' +
      '</div>';

    if (ranking.length === 0) {
      return head + '<p class="muted">Ningun aeropuerto supero el umbral.</p>';
    }

    var rows = ranking.map(function (e) {
      return '<tr>' +
        '<td><code>' + escapeHtml(e.codigo) + '</code></td>' +
        '<td class="num">' + fmtNumber(e.ocurrencias) + '</td>' +
      '</tr>';
    }).join('');

    return head +
      '<div class="scroll-y">' +
        '<table class="data">' +
          '<thead><tr><th>codigo</th><th>ocurrencias</th></tr></thead>' +
          '<tbody>' + rows + '</tbody>' +
        '</table>' +
      '</div>';
  }

  // -------------------- selector por fase --------------------

  var RENDERERS = {
    fase_01: { params: renderParamsFase01, results: renderResultsFase01 },
    fase_02: { params: renderParamsFase02, results: renderResultsFase02 },
    fase_03: { params: renderParamsFase03, results: renderResultsFase03 },
    fase_04: { params: renderParamsFase04, results: renderResultsFase04 }
  };

  function fallback(label, obj) {
    return '<p class="muted">Renderizado generico (fase desconocida).</p>' +
      '<pre>' + escapeHtml(JSON.stringify(obj, null, 2)) + '</pre>';
  }

  function renderRun(ejec) {
    var r = RENDERERS[ejec.fase];
    return {
      paramsHtml:  r ? r.params(ejec.parametros || {})   : fallback('parametros', ejec.parametros),
      resultsHtml: r ? r.results(ejec.resultados || {}) : fallback('resultados', ejec.resultados)
    };
  }

  // -------------------- exportacion --------------------

  global.PL2Render = {
    renderRun: renderRun,
    phaseBadge: phaseBadge,
    fmtTs: fmtTs,
    fmtNumber: fmtNumber,
    escapeHtml: escapeHtml
  };
})(window);
