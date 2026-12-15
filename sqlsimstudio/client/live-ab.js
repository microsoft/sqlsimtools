let liveSnapshot = null;
let liveStarting = false;
let liveAwaitingStatus = false;
let livePollTimer = null;
let liveRefreshSequence = 0;
let liveInputPending = false;
let liveSqlFile = null;
let liveReplayFile = null;
let liveWorkloadGroups = [];
let liveSeries = { a: [], b: [] };
const liveQueryTableKeys = new WeakMap();
const liveActiveStates = ['starting', 'running', 'stopping'];
const liveForm = document.querySelector('#live-form');
const liveStatus = document.querySelector('#live-status');
const liveMode = document.querySelector('#live-mode');
document.querySelector('#live-compare').addEventListener('click', () => {
  try {
    const pair = ['a', 'b'].map(side => ({
      ...importedComparisonRun(liveSnapshot[side].result, `Source ${side.toUpperCase()}`,
        liveSnapshot.statisticsSource || (liveSnapshot[side].result.configuration?.query_stats ? 'runtime' : 'none'),
        'live', liveSnapshot[side].queryStore ?? null),
      id: `live-${liveSnapshot.id}-${side}`,
      source: 'live-ab',
      liveComparisonId: liveSnapshot.id,
      liveComparisonSide: side
    }));
    pair.forEach(run => validateLiveComparisonResult(run.result));
    liveComparisonRuns = [...pair, ...liveComparisonRuns.filter(run => run.liveComparisonId !== liveSnapshot.id)]
      .slice(0, MAX_IMPORTED_RUNS);
    populateRunPickers({ baseline: pair[0].id, candidate: pair[1].id });
    switchView('compare');
    window.scrollTo({ top: 0, left: 0, behavior: 'instant' });
  } catch (error) {
    showError(error.message);
  }
});

function syncLiveMode(locked = liveStarting || liveAwaitingStatus || liveInputPending || liveSnapshot?.active === true) {
  const mode = liveMode.value;
  document.querySelectorAll('[data-live-panel]').forEach(panel => {
    const selected = panel.dataset.livePanel === mode;
    panel.classList.toggle('hidden', !selected);
    panel.querySelectorAll('input, textarea, select, button').forEach(input => { input.disabled = locked || !selected; });
  });
  const replay = mode === 'replay';
  document.querySelector('#live-mode option[value="replay"]').disabled =
    document.querySelector('#live-engine').value === 'sqlpysim';
  document.querySelector('#live-threads-label').textContent = replay ? 'Stress connections per source' : 'Connections per source';
  document.querySelector('#live-iterations-label').textContent = replay ? 'Replay passes' : 'Iterations per connection';
  for (const id of ['threads', 'iterations']) {
    const input = document.querySelector(`#live-${id}`);
    input.closest('label').classList.toggle('hidden', mode === 'workload');
    input.disabled = locked || mode === 'workload' ||
      (id === 'threads' && replay && document.querySelector('#live-replay-mode').value === 'fast');
  }
  document.querySelector('#live-runtime').disabled = locked || replay;
  const python = document.querySelector('#live-engine').value === 'sqlpysim';
  for (const application of liveForm.querySelectorAll('[name="applicationName"]')) {
    application.disabled = locked || python;
    if (python) {
      if (application.value) application.dataset.previousValue = application.value;
      application.value = '';
    } else if (application.dataset.previousValue !== undefined) {
      application.value = application.dataset.previousValue;
      delete application.dataset.previousValue;
    }
  }
  document.querySelector('#live-prepared-note').textContent = python
    ? 'Accepted but ignored by sqlpysim' : 'Prepare once per connection';
  const reconnect = document.querySelector('#live-reconnect').checked;
  document.querySelector('#live-pooling').disabled = locked || !reconnect;
  if (!reconnect) document.querySelector('#live-pooling').checked = false;
  const statistics = document.querySelector('#live-statistics-source').value;
  document.querySelector('#live-options-summary').textContent =
    `Statistics: ${{ none: 'None', runtime: 'Runtime', 'query-store': 'Query Store' }[statistics]} · execution options`;
  const note = document.querySelector('#live-statistics-note');
  note.classList.toggle('hidden', statistics === 'none');
  note.textContent = `${statisticsSourceNote(statistics, replay)} Applies equally to Source A and Source B.`;
}

function liveSharedConfiguration() {
  const mode = liveMode.value;
  const replay = mode === 'replay';
  const number = id => Number(document.querySelector(`#live-${id}`).value);
  if (mode === 'file' && !liveSqlFile) throw new Error('Choose a SQL script before running.');
  if (replay && !liveReplayFile) throw new Error('Choose a replay XML file before running.');
  if (mode === 'workload' && !liveWorkloadGroups.length) throw new Error('Select a workload JSON before running.');
  return {
    engine: document.querySelector('#live-engine').value,
    mode,
    query: mode === 'query' ? document.querySelector('#live-query').value : null,
    inputFileName: mode === 'file' ? liveSqlFile.name : replay ? liveReplayFile.name : null,
    inputContent: mode === 'file' ? liveSqlFile.content : replay ? liveReplayFile.content : null,
    replayMode: replay ? document.querySelector('#live-replay-mode').value : null,
    workloadGroups: mode === 'workload'
      ? liveWorkloadGroups.map(({ fileName, content, threads, iterations, thinkTimeMs }) =>
        ({ fileName, content, threads, iterations, thinkTimeMs }))
      : null,
    threads: mode === 'workload'
      ? liveWorkloadGroups.reduce((total, group) => total + group.threads, 0)
      : replay && document.querySelector('#live-replay-mode').value === 'fast' ? 1 : number('threads'),
    iterations: mode === 'workload' ? 1 : number('iterations'),
    queryTimeoutSeconds: number('timeout'),
    maxRuntimeSeconds: !replay && document.querySelector('#live-runtime').value ? number('runtime') : null,
    statisticsSource: document.querySelector('#live-statistics-source').value,
    preparedStatements: document.querySelector('#live-prepared').checked,
    reconnect: document.querySelector('#live-reconnect').checked,
    connectionPooling: document.querySelector('#live-pooling').checked,
    stopOnError: document.querySelector('#live-stop-on-error').checked
  };
}

async function loadLiveInput(input, load) {
  if (!input.files.length) return;
  liveInputPending = true;
  updateLiveControls();
  try {
    await load(Array.from(input.files));
    liveStatus.classList.remove('is-error');
  } catch (error) {
    input.value = '';
    liveStatus.textContent = error.message;
    liveStatus.classList.add('is-error');
  } finally {
    liveInputPending = false;
    updateLiveControls();
  }
}

function liveSource(side) {
  return document.querySelector(`#live-${side}`);
}

function setLiveStage(stage) {
  const view = document.querySelector('#live-view');
  if (view.dataset.stage === stage) return;
  view.dataset.stage = stage;
  document.querySelector('#live-stage-description').textContent = stage === 'setup'
    ? 'Configure two sources and one shared workload, then run the comparison.'
    : 'One workload. Two independent sources. Side-by-side execution.';
  if (view.classList.contains('active')) {
    window.scrollTo({ top: 0, left: 0, behavior: 'instant' });
  }
}

function syncLiveAuthentication(source) {
  const rule = authenticationRules[source.querySelector('[name="authentication"]').value];
  for (const [field, visibility, label] of [
    ['username', rule.user, rule.userLabel || 'Username'],
    ['secret', rule.secret, rule.secretLabel || 'Password']
  ]) {
    const input = source.querySelector(`[name="${field}"]`);
    input.closest('label').classList.toggle('hidden', visibility === 'none');
    input.closest('label').querySelector('span').textContent = label;
    input.required = visibility === 'required';
    if (visibility === 'none') input.value = '';
  }
  source.querySelector('.live-auth-note').textContent = rule.note;
}

function liveTarget(side) {
  const source = liveSource(side);
  const value = name => source.querySelector(`[name="${name}"]`).value.trim();
  const rule = authenticationRules[value('authentication')];
  return {
    server: value('server'),
    database: value('database'),
    authentication: value('authentication'),
    username: rule.user === 'none' ? null : value('username') || null,
    secret: rule.secret === 'none' ? null : source.querySelector('[name="secret"]').value,
    encryption: value('encryption'),
    trustServerCertificate: source.querySelector('[name="trustServerCertificate"]').checked,
    loginTimeoutSeconds: value('loginTimeoutSeconds') ? Number(value('loginTimeoutSeconds')) : null,
    retryCount: value('retryCount') ? Number(value('retryCount')) : null,
    applicationName: document.querySelector('#live-engine').value === 'sqlpysim' ? null : value('applicationName') || null,
    certificateHostname: value('certificateHostname') || null,
    readOnlyIntent: source.querySelector('[name="readOnlyIntent"]').checked,
    multiSubnetFailover: source.querySelector('[name="multiSubnetFailover"]').checked
  };
}

function updateLiveControls() {
  const active = liveStarting || liveAwaitingStatus || liveSnapshot?.active === true;
  const locked = active || liveInputPending;
  liveComparisonIsRunning = active;
  liveForm.querySelectorAll('input, select, textarea').forEach(input => { input.disabled = locked; });
  syncLiveMode(locked);
  document.querySelector('#live-run').disabled = locked;
  document.querySelector('#live-edit').disabled = active;
  document.querySelector('#live-monitor').classList.toggle('hidden', !liveSnapshot?.id);
  document.querySelector('#live-compare').disabled = active || !liveSnapshot?.id ||
    !['a', 'b'].every(side => liveSnapshot[side].state === 'completed' &&
      liveSnapshot[side].result?.success === true &&
      !liveIncomplete(liveSnapshot[side], liveMeasurements(liveSnapshot[side])));
  document.querySelector('#live-stop').disabled = !(liveAwaitingStatus || liveSnapshot?.active);
  for (const side of ['a', 'b']) {
    const snapshot = liveSnapshot?.[side];
    liveSource(side).querySelector('[data-live-stop]').disabled = !liveActiveStates.includes(snapshot?.state);
    liveSource(side).querySelector('[data-live-export]').disabled = !snapshot?.result;
  }
}

function liveMeasurements(snapshot) {
  const progress = snapshot.progress;
  const result = liveActiveStates.includes(snapshot.state) ? null : snapshot.result;
  const metrics = result?.metrics;
  const elapsed = metrics?.total_runtime_seconds ?? progress?.elapsed_seconds
    ?? (snapshot.startedAt ? Math.max(0, (Date.parse(snapshot.completedAt || new Date().toISOString()) - Date.parse(snapshot.startedAt)) / 1000) : null);
  const executions = result?.replay_summary?.result?.events ?? metrics?.query_execution_operations?.total
    ?? (progress ? (progress.successful_executions ?? 0) + (progress.failed_executions ?? 0) : null);
  const errors = metrics?.errors?.total
    ?? (progress ? (progress.failed_executions ?? 0) + (progress.failed_connections ?? 0) : null);
  const throughput = result && executions !== null && elapsed > 0
    ? executions / elapsed : progress?.throughput_per_second;
  const average = metrics?.query_execution_operations?.avg_elapsed_ms
    ?? (executions > 0 && metrics?.total_query_execution_time_seconds != null
      ? metrics.total_query_execution_time_seconds * 1000 / executions : null);
  return { elapsed, executions, errors, throughput, average };
}

function renderLiveSource(side, snapshot, target, measurements) {
  const source = liveSource(side);
  source.querySelector('[data-live-state]').textContent = snapshot.state[0].toUpperCase() + snapshot.state.slice(1);
  source.dataset.state = snapshot.state;
  source.querySelector('[data-live-target]').textContent = target || 'Connection not configured';
  const { elapsed, executions, errors, throughput, average } = measurements;
  const display = (name, value, suffix = '', digits = 0) => {
    source.querySelector(`[data-live-metric="${name}"]`).textContent = Number.isFinite(value)
      ? `${value.toLocaleString(undefined, name === 'throughput'
        ? { maximumSignificantDigits: 4 } : { maximumFractionDigits: digits })}${suffix}`
      : name === 'throughput' ? '--' : 'Not measured';
  };
  display('elapsed', elapsed, ' s', 2);
  display('throughput', throughput, '', 2);
  display('executions', executions);
  display('errors', errors);
  display('execution', average, ' ms', 3);
  source.querySelector('[data-live-metric="exit"]').textContent = snapshot.exitCode ?? 'Not available';
  source.querySelector('[data-live-rate-note]').textContent = !Number.isFinite(throughput)
    ? 'Waiting for engine measurements'
    : liveIncomplete(snapshot, measurements) ? 'Retained overall rate - partial run'
      : liveActiveStates.includes(snapshot.state) ? 'Live cumulative rate - provisional'
        : 'Final overall rate - includes setup time';
  const logs = (snapshot.logs || []).map(entry => `[${entry.level}] ${entry.source}: ${entry.message}`).join('\n');
  source.querySelector('[data-live-log]').textContent = logs || (snapshot.id ? 'Waiting for engine output.' : 'No execution yet.');
  renderLiveSourceQueryStatistics(source, snapshot);
  if (snapshot.state === 'failed') source.querySelector('.live-diagnostics').open = true;
}

function renderLiveSourceQueryStatistics(source, snapshot) {
  const table = source.querySelector('[data-live-query-table]');
  const stats = snapshot.result?.query_stats ?? snapshot.liveQueryStats?.query_stats;
  const queries = snapshot.queryStore ? queryStoreQueryStatistics(snapshot.queryStore) : stats?.queries || [];
  source.querySelector('[data-live-query-report]').classList.toggle('hidden', queries.length === 0);
  const note = source.querySelector('[data-live-query-note]');
  note.textContent = snapshot.queryStore
    ? `${queries.length ? '' : 'Query Store recorded no attributable execution delta. '}${snapshot.queryStore.warning} Use Compare results and Export comparison to retain these deltas.`
    : queries.length ? (['stopped', 'failed'].includes(snapshot.state)
      ? 'Partial runtime statistics retained from this source.' : 'Runtime per-query CPU, elapsed time, I/O, and execution counts.')
      : liveSnapshot?.statisticsSource === 'query-store'
        ? 'Query Store deltas appear after this source completes; they are not live samples.'
        : liveSnapshot?.statisticsSource === 'runtime'
          ? 'Waiting for the first query-statistics snapshot.'
          : 'Statistics were not collected. Select Server statistics before running.';
  const key = JSON.stringify([snapshot.id, queries]);
  if (liveQueryTableKeys.get(table) !== key) {
    table.querySelectorAll('.query-report-row').forEach(row => row.remove());
    appendRuntimeQueryRows(table, queries);
    liveQueryTableKeys.set(table, key);
  }
}

function renderLiveCharts(measurements) {
  for (const side of ['a', 'b']) {
    const { elapsed, throughput } = measurements[side];
    if (!Number.isFinite(elapsed) || elapsed < 0 || !Number.isFinite(throughput) || throughput < 0) continue;
    const samples = liveSeries[side];
    const last = samples.at(-1);
    if (last && elapsed < last.time) continue;
    const point = { time: elapsed, rate: throughput };
    if (last?.time === elapsed) samples[samples.length - 1] = point;
    else samples.push(point);
    if (samples.length > 300) samples.shift();
  }
  const points = [...liveSeries.a, ...liveSeries.b];
  const peak = Math.max(0, ...points.map(point => point.rate)) || 1;
  const magnitude = 10 ** Math.floor(Math.log10(peak));
  const maximum = Math.ceil(peak / magnitude) * magnitude;
  const end = Math.max(0, ...points.map(point => point.time)) || 1;
  for (const side of ['a', 'b']) {
    const source = liveSource(side);
    const chart = source.querySelector('[data-live-chart]');
    chart.dataset.scaleMax = maximum;
    chart.dataset.timeMax = end;
    chart.dataset.samples = liveSeries[side].length;
    const coordinates = liveSeries[side].map(point => ({
      x: point.time / end * 600, y: 170 - point.rate / maximum * 160
    }));
    const line = coordinates.map((point, index) =>
      `${index === 0 ? 'M' : 'L'}${point.x.toFixed(2)} ${point.y.toFixed(2)}`).join(' ');
    source.querySelector('[data-live-line]').setAttribute('d', line);
    const first = coordinates[0];
    const last = coordinates.at(-1);
    source.querySelector('[data-live-area]').setAttribute('d', last
      ? `${line} L${last.x.toFixed(2)} 170 L${first.x.toFixed(2)} 170 Z` : '');
    const dot = source.querySelector('[data-live-point]');
    dot.classList.toggle('hidden', !last);
    if (last) {
      dot.setAttribute('cx', last.x);
      dot.setAttribute('cy', last.y);
    }
    source.querySelector('[data-live-chart-empty]').classList.toggle('hidden', !!last);
    source.querySelector('[data-live-scale]').textContent = points.length
      ? `0 - ${maximum.toLocaleString()} exec/sec` : 'Shared scale';
    source.querySelector('[data-live-chart-end]').textContent = points.length
      ? `${end.toLocaleString(undefined, { maximumFractionDigits: 3 })} s` : '--';
    chart.setAttribute('aria-label', `Source ${side.toUpperCase()} overall throughput; ${liveSeries[side].length} measured samples`);
  }
}

function liveIncomplete(snapshot, measurements) {
  return ['failed', 'stopped'].includes(snapshot.state) || snapshot.result?.success === false
    || snapshot.result?.stop_reason === 'maxruntime' || snapshot.result?.cancelled_executions > 0
    || measurements.errors > 0;
}

function renderLiveComparison(snapshot, measurements) {
  const board = document.querySelector('#live-scoreboard');
  const phase = document.querySelector('#live-comparison-phase');
  const title = document.querySelector('#live-comparison-title');
  const detail = document.querySelector('#live-comparison-detail');
  const delta = document.querySelector('#live-throughput-delta');
  board.dataset.leader = '';
  delta.textContent = '--';
  const partial = ['a', 'b'].some(side => liveIncomplete(snapshot[side], measurements[side]));
  board.dataset.phase = partial ? 'partial' : snapshot.active ? 'live' : snapshot.id ? 'final' : 'ready';
  phase.textContent = partial ? 'Incomplete comparison'
    : snapshot.active ? 'Live reading' : snapshot.id ? 'Final comparison' : 'Ready';
  if (partial) {
    title.textContent = 'A partial run is not a performance verdict.';
    detail.textContent = `Source A: ${snapshot.a.state}. Source B: ${snapshot.b.state}. Measurements remain visible; review errors and stopped runs before comparing.`;
    return;
  }
  const finished = ['a', 'b'].filter(side => snapshot[side].state === 'completed');
  if (snapshot.active && finished.length === 1) {
    const side = finished[0].toUpperCase();
    title.textContent = `Source ${side} finished; the other source is still running.`;
    detail.textContent = 'The finished source is frozen. The final throughput difference will appear when both runs finish.';
    return;
  }
  const a = measurements.a.throughput;
  const b = measurements.b.throughput;
  if (!Number.isFinite(a) || !Number.isFinite(b) || a < 0 || b < 0) {
    title.textContent = snapshot.id ? 'Waiting for both measurements.' : 'One workload. Two perspectives.';
    detail.textContent = 'Overall throughput is completed executions divided by total runtime, including connection and setup time.';
    return;
  }
  if (a === 0) {
    title.textContent = b === 0 ? 'Both sources report zero throughput.' : 'Source B is reporting throughput; A is still at zero.';
    detail.textContent = 'A percentage difference is not defined while Source A throughput is zero.';
    return;
  }
  const percent = (b - a) / a * 100;
  const difference = Math.abs(percent) > 0 && Math.abs(percent) < 0.1
    ? '<0.1' : Math.abs(percent).toLocaleString(undefined, { minimumFractionDigits: 1, maximumFractionDigits: 1 });
  delta.textContent = `${percent > 0 ? '+' : percent < 0 ? '-' : ''}${difference}%`;
  board.dataset.leader = b > a ? 'b' : a > b ? 'a' : '';
  title.textContent = b > a ? 'Source B has higher overall throughput.'
    : a > b ? 'Source A has higher overall throughput.' : 'Both sources have the same measured throughput.';
  detail.textContent = snapshot.active
    ? 'Provisional cumulative readings, not a final result. Both sources are still running independently.'
    : 'Final overall rates are frozen. Different targets and setup conditions are not proof of cause.';
}

function applyLiveSnapshot(snapshot) {
  const newRun = snapshot.id && snapshot.id !== liveSnapshot?.id;
  const finished = snapshot.id && !snapshot.active && (newRun || liveSnapshot?.active);
  if (snapshot.id !== liveSnapshot?.id) liveSeries = { a: [], b: [] };
  liveSnapshot = snapshot;
  if (finished) refreshConnectionHistory();
  liveAwaitingStatus = false;
  const measurements = { a: liveMeasurements(snapshot.a), b: liveMeasurements(snapshot.b) };
  for (const side of ['a', 'b']) {
    renderLiveSource(side, snapshot[side], snapshot[side === 'a' ? 'targetA' : 'targetB'], measurements[side]);
  }
  renderLiveCharts(measurements);
  renderLiveComparison(snapshot, measurements);
  if (newRun) {
    if (['query', 'file', 'workload', 'replay'].includes(snapshot.mode)) liveMode.value = snapshot.mode;
    if (['sqlsim', 'sqlpysim'].includes(snapshot.a.engine)) document.querySelector('#live-engine').value = snapshot.a.engine;
    document.querySelector('#live-statistics-source').value = snapshot.statisticsSource || 'none';
    setLiveStage('monitor');
  }
  if (snapshot.id) {
    liveStatus.textContent = snapshot.active
      ? 'Live comparison in progress. Each source runs independently; stopping one does not stop the other.'
      : `Comparison finished. Source A: ${snapshot.a.state}. Source B: ${snapshot.b.state}.`;
  }
  liveStatus.classList.remove('is-error');
  updateLiveControls();
  if (newRun && document.querySelector('#live-view').classList.contains('active')) {
    window.scrollTo({ top: 0, left: 0, behavior: 'instant' });
  }
}

async function refreshLiveComparison() {
  if (!isServerMode() || shuttingDown) return;
  clearTimeout(livePollTimer);
  const sequence = ++liveRefreshSequence;
  try {
    const response = await studioFetch('/api/live-comparison', { credentials: 'same-origin', cache: 'no-store' });
    if (!response.ok) throw new Error(`Live A/B status could not be loaded (HTTP ${response.status}).`);
    const snapshot = await response.json();
    if (sequence === liveRefreshSequence) applyLiveSnapshot(snapshot);
  } catch (error) {
    if (sequence === liveRefreshSequence) {
      liveStatus.textContent = error.message;
      liveStatus.classList.add('is-error');
    }
  } finally {
    if (sequence === liveRefreshSequence && liveComparisonIsRunning && !shuttingDown) {
      livePollTimer = setTimeout(refreshLiveComparison, 1000);
    }
  }
}

async function stopLiveComparison(side = '') {
  const button = side ? liveSource(side).querySelector('[data-live-stop]') : document.querySelector('#live-stop');
  button.disabled = true;
  try {
    const response = await studioFetch(`/api/live-comparison${side ? `/${side}` : ''}`, {
      method: 'DELETE', credentials: 'same-origin'
    });
    if (!response.ok && response.status !== 404) throw new Error(`Stop failed (HTTP ${response.status}).`);
    await refreshLiveComparison();
  } catch (error) {
    liveStatus.textContent = error.message;
    liveStatus.classList.add('is-error');
    updateLiveControls();
  }
}

for (const side of ['a', 'b']) {
  const source = liveSource(side);
  source.append(document.querySelector('#live-source-template').content.cloneNode(true));
  source.querySelector('h2').textContent = `Source ${side.toUpperCase()}`;
  const auth = source.querySelector('[name="authentication"]');
  auth.replaceChildren(...Array.from(authentication.options, option => option.cloneNode(true)));
  auth.value = 'integrated';
  auth.addEventListener('change', () => syncLiveAuthentication(source));
  attachConnectionHistory(source.querySelector('[name="server"]'), source.querySelector('[name="database"]'), `live-${side}`);
  syncLiveAuthentication(source);
  source.querySelector('[data-live-stop]').addEventListener('click', () => stopLiveComparison(side));
  source.querySelector('[data-live-export]').addEventListener('click', () => {
    const result = liveSnapshot?.[side]?.result;
    if (!result) return;
    downloadBlob(new Blob([JSON.stringify(result, null, 2)], { type: 'application/json' }),
      `sqlsim-live-${side}-${liveSnapshot.id}.json`);
  });
}

liveMode.addEventListener('change', () => syncLiveMode());
document.querySelectorAll('[data-live-browse]').forEach(button => {
  button.addEventListener('click', () => {
    document.getElementById(button.dataset.liveBrowse).click();
  });
});
document.querySelector('#live-replay-mode').addEventListener('change', () => syncLiveMode());
document.querySelector('#live-statistics-source').addEventListener('change', () => syncLiveMode());
document.querySelector('#live-reconnect').addEventListener('change', () => syncLiveMode());
document.querySelector('#live-engine').addEventListener('change', () => {
  if (liveMode.value === 'replay' && document.querySelector('#live-engine').value === 'sqlpysim') {
    liveMode.value = 'file';
    liveStatus.textContent = 'Replay requires the native sqlsim engine. SQL file mode selected.';
  }
  syncLiveMode();
});
document.querySelector('#live-sql-file').addEventListener('change', event => {
  loadLiveInput(event.target, async ([file]) => {
    liveSqlFile = null;
    document.querySelector('#live-sql-file-caption').textContent = '.sql · up to 1 MB · shared by both sources';
    document.querySelector('#live-sql-summary').textContent = 'Choose a SQL script.';
    const preview = document.querySelector('#live-sql-preview');
    preview.classList.add('hidden');
    const selected = await readStudioInputFile(file, 'sql');
    if (!selected.content.trim()) throw new Error('The SQL script is empty.');
    liveSqlFile = selected;
    document.querySelector('#live-sql-file-caption').textContent = selected.name;
    document.querySelector('#live-sql-summary').textContent =
      `${selected.name} · ${countSqlBatches(selected.content)} batches per iteration · same script on both sources`;
    preview.querySelector('pre').textContent = selected.content.slice(0, 20_000);
    preview.classList.remove('hidden');
    liveStatus.textContent = 'Shared SQL script loaded.';
  });
});
document.querySelector('#live-replay-file').addEventListener('change', event => {
  loadLiveInput(event.target, async ([file]) => {
    liveReplayFile = null;
    document.querySelector('#live-replay-file-caption').textContent = 'Converted .xml · up to 100 MB · shared by both sources';
    document.querySelector('#live-replay-summary').textContent = 'Choose a converted replay XML file.';
    const preview = document.querySelector('#live-replay-preview');
    preview.classList.add('hidden');
    const selected = await readStudioInputFile(file, 'replay');
    const summary = inspectReplayXml(selected.content);
    liveReplayFile = selected;
    document.querySelector('#live-replay-file-caption').textContent = selected.name;
    document.querySelector('#live-replay-summary').textContent =
      `${selected.name} · ${summary.totalEvents} events · ${summary.recognizedEvents} recognized · ` +
      `${summary.skippedEvents} skipped · ${summary.sessionCount} captured SPIDs. ` +
      `${summary.databases.length ? `Captured database ${summary.databases[0]}` : 'Database context'} redirects separately to each source.`;
    preview.querySelector('pre').textContent = summary.events.slice(0, 20)
      .map(event => `[SPID ${event.sessionId}] ${event.statement || '(no executable SQL)'}`).join('\n\n').slice(0, 20_000);
    preview.classList.remove('hidden');
    liveStatus.textContent = 'Shared replay passed preflight. Review its SQL and routing warning before running.';
  });
});
document.querySelector('#live-workload-json').addEventListener('change', event => {
  loadLiveInput(event.target, async ([file]) => {
    liveWorkloadGroups = [];
    document.querySelector('#live-workload-json-caption').textContent = 'One .json file · inline SQL groups · up to 10 MB';
    document.querySelector('#live-workload-summary').textContent = 'Select one workload JSON shared by both sources.';
    const preview = document.querySelector('#live-workload-preview');
    preview.classList.add('hidden');
    preview.querySelector('pre').textContent = '';
    if (!file.name.toLowerCase().endsWith('.json')) throw new Error('Choose a .json workload file.');
    if (file.size > 10_000_000) throw new Error('Workload JSON must be 10 MB or smaller.');
    const content = await file.text();
    let definition;
    try {
      definition = importWorkloadDefinition(content, { strict: true });
    } catch (error) {
      throw new Error(error instanceof SyntaxError ? 'The workload file is not valid JSON.' : error.message);
    }
    liveWorkloadGroups = definition.imported;
    document.querySelector('#live-workload-json-caption').textContent = file.name;
    event.target.value = '';
    const count = liveWorkloadGroups.length;
    const connections = liveWorkloadGroups.reduce((total, group) => total + group.threads, 0);
    document.querySelector('#live-workload-summary').textContent =
      `${count} group${count === 1 ? '' : 's'} · ${connections.toLocaleString()} connection${connections === 1 ? '' : 's'} per source · one shared definition`;
    preview.querySelector('pre').textContent = content.slice(0, 20_000);
    preview.classList.remove('hidden');
    liveStatus.textContent = 'Shared workload JSON loaded. Both sources will run this definition.';
  });
});

liveForm.addEventListener('submit', async event => {
  event.preventDefault();
  if (!liveForm.reportValidity() || liveStarting || liveAwaitingStatus || liveInputPending || liveSnapshot?.active) return;
  if (!isServerMode()) {
    liveStatus.textContent = 'Start the Studio application to connect to live SQL sources.';
    liveStatus.classList.add('is-error');
    return;
  }
  let shared;
  try {
    shared = liveSharedConfiguration();
  } catch (error) {
    liveStatus.textContent = error.message;
    liveStatus.classList.add('is-error');
    return;
  }
  const request = {
    ...shared,
    a: liveTarget('a'),
    b: liveTarget('b')
  };
  liveStarting = true;
  liveAwaitingStatus = true;
  ++liveRefreshSequence;
  clearTimeout(livePollTimer);
  updateLiveControls();
  liveStatus.textContent = 'Starting both sources...';
  liveStatus.classList.remove('is-error');
  try {
    const response = await studioFetch('/api/live-comparison', {
      method: 'POST', credentials: 'same-origin',
      headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(request)
    });
    const result = await response.json();
    if (!response.ok || !result.success) throw new Error(result.error || `Start failed (HTTP ${response.status}).`);
    liveForm.querySelectorAll('[name="secret"]').forEach(input => { input.value = ''; });
    setLiveStage('monitor');
    await refreshLiveComparison();
  } catch (error) {
    await refreshLiveComparison();
    liveStatus.textContent = error.message;
    liveStatus.classList.add('is-error');
  } finally {
    liveStarting = false;
    updateLiveControls();
  }
});

document.querySelector('#live-stop').addEventListener('click', () => stopLiveComparison());
document.querySelector('#live-edit').addEventListener('click', () => {
  if (liveStarting || liveAwaitingStatus || liveSnapshot?.active) return;
  setLiveStage('setup');
  liveSource('a').querySelector('[name="server"]').focus({ preventScroll: true });
});
document.querySelector('#live-monitor').addEventListener('click', () => {
  if (liveSnapshot?.id) setLiveStage('monitor');
});
document.querySelector('[data-view="live"]').addEventListener('click', refreshLiveComparison);
window.addEventListener('load', refreshLiveComparison);
window.addEventListener('hashchange', () => {
  if (window.location.hash === '#live') refreshLiveComparison();
});
syncLiveMode();
