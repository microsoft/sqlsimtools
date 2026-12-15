const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { test, expect } = require('@playwright/test');

const clientDirectory = path.join(__dirname, '..', 'client');
const replayXml = '<replay target_database="studio_original_capture_database">' +
  [101, 102].map((spid, index) =>
    `<event name="sql_batch_completed" timestamp="2026-01-15T10:00:0${index}.000Z">` +
    '<data name="batch_text"><value>SELECT DB_NAME();</value></data>' +
    `<action name="session_id"><value>${spid}</value></action>` +
    '<action name="database_name"><value>studio_original_capture_database</value></action></event>').join('') +
  '</replay>';
const upload = (name, content) => ({ name, mimeType: 'text/plain', buffer: Buffer.from(content) });
const emptyRun = () => ({
  id: null, state: 'idle', progress: null, result: null, logs: [],
  startedAt: null, completedAt: null, exitCode: null
});
const emptyPair = () => ({ id: null, active: false, a: emptyRun(), b: emptyRun() });
const running = id => ({
  ...emptyRun(), id, state: 'running', startedAt: new Date().toISOString(),
  progress: { elapsed_seconds: 2, successful_executions: 4, failed_executions: 0, failed_connections: 0, throughput_per_second: 2 }
});
const completedPair = (id = 'final-pair') => ({
  id, active: false, targetA: 'alpha / database-a', targetB: 'beta / database-b',
  ...Object.fromEntries(['a', 'b'].map((side, index) => [side, {
    ...emptyRun(), id: `${id}-${side}`, state: 'completed', exitCode: 0,
    result: {
      success: true, execution_elapsed_seconds: 0.25,
      configuration: {
        server: index ? 'beta' : 'alpha', database: `database-${side}`, threads: 1,
        iterations_per_thread: 4, total_batches: 4, batches: ['SELECT 1;'],
        authentication: index ? 'SQL' : 'Windows', encryption: index ? 'strict' : 'mandatory',
        stream_json: true
      },
      metrics: {
        total_runtime_seconds: index ? 1 : 2, total_query_execution_time_seconds: 0.5,
        query_execution_operations: { total: 4 }, errors: { total: 0 }
      }
    }
  }]))
});

async function mockStudio(page) {
  const state = { pair: emptyPair(), posts: [], deletes: [], nextError: null, statusError: false, statusErrorAfterStart: false, recentConnections: [], clearHistoryError: false };
  await page.route('http://studio.test/**', async route => {
    const request = route.request();
    const url = new URL(request.url());
    if (url.pathname === '/api/settings/recent-connections' && request.method() === 'DELETE') {
      if (state.clearHistoryError) return route.fulfill({ status: 500, json: { error: 'History could not be cleared.' } });
      state.recentConnections = [];
      return route.fulfill({ json: { recentConnections: [] } });
    }
    if (url.pathname === '/api/settings') return route.fulfill({ json: { theme: null, recentConnections: state.recentConnections } });
    if (url.pathname === '/api/live-comparison' && request.method() === 'POST') {
      state.posts.push(request.postDataJSON());
      if (state.nextError) return route.fulfill({ status: 400, json: { success: false, error: state.nextError } });
      state.pair = {
        id: 'pair-1', active: true, a: running('a-1'), b: running('b-1'),
        statisticsSource: request.postDataJSON().statisticsSource || 'none',
        targetA: 'alpha / database-a', targetB: 'beta / database-b'
      };
      if (state.statusErrorAfterStart) state.statusError = true;
      return route.fulfill({ status: 202, json: { success: true, runId: 'pair-1' } });
    }
    if (url.pathname.startsWith('/api/live-comparison') && request.method() === 'DELETE') {
      state.deletes.push(url.pathname);
      for (const side of ['a', 'b']) {
        if (url.pathname === '/api/live-comparison' || url.pathname.endsWith(`/${side}`)) {
          state.pair[side].state = 'stopped';
        }
      }
      state.pair.active = ['a', 'b'].some(side => state.pair[side].state === 'running');
      return route.fulfill({ status: 202 });
    }
    if (url.pathname === '/api/live-comparison') {
      return route.fulfill(state.statusError ? { status: 503 } : { json: state.pair });
    }
    if (url.pathname === '/api/health') {
      return route.fulfill({ json: { version: '1.0.0', releaseStage: 'Public Preview', supportsEntraInteractive: true } });
    }
    if (url.pathname === '/api/runs/history') return route.fulfill({ json: [] });
    if (url.pathname.startsWith('/api/')) return route.fulfill({ json: {} });
    const relative = url.pathname === '/' ? 'index.html' : url.pathname.slice(1);
    const file = path.join(clientDirectory, relative);
    if (!fs.existsSync(file)) return route.fulfill({ status: 404 });
    const contentType = relative.endsWith('.js') ? 'text/javascript'
      : relative.endsWith('.css') ? 'text/css' : 'text/html';
    return route.fulfill({ contentType, body: fs.readFileSync(file) });
  });
  await page.goto('http://studio.test/#live');
  await expect(page.locator('#live-view')).toBeVisible();
  return state;
}

async function fillTargets(page) {
  for (const [side, server, database] of [['a', 'alpha', 'database-a'], ['b', 'beta', 'database-b']]) {
    await page.locator(`#live-${side} [name="server"]`).fill(server);
    await page.locator(`#live-${side} [name="database"]`).fill(database);
  }
}

test('shares editable recent targets across Configure and Live A/B and clears only history', async ({ page }) => {
  const state = await mockStudio(page);
  state.recentConnections = [
    { server: 'alpha', database: 'database-a' },
    { server: 'ALPHA', database: 'another-a' },
    { server: 'beta', database: 'database-b' }
  ];
  await page.evaluate(() => loadRecentConnections());
  const options = selector => page.locator(`${selector} option`).evaluateAll(items => items.map(item => item.value));
  expect(await options('#recent-servers')).toEqual(['alpha', 'beta']);
  for (const [key, selector, server, databases] of [
    ['live-a', '#live-a [name="server"]', 'alpha', ['database-a', 'another-a']],
    ['live-b', '#live-b [name="server"]', 'beta', ['database-b']],
    ['configure', '#server', 'ALPHA', ['database-a', 'another-a']]
  ]) {
    if (key === 'configure') await page.locator('[data-view="configure"]').click();
    await page.locator(selector).fill(server);
    await expect(page.locator(selector)).toHaveAttribute('list', 'recent-servers');
    expect(await options(`#recent-databases-${key}`)).toEqual(databases);
  }
  await page.locator('#database').fill('typed-new-database');
  await page.locator('#server').fill('typed-new-server');
  expect(await options('#recent-databases-configure')).toEqual([]);
  await page.locator('#open-app-settings').click();
  state.clearHistoryError = true;
  await page.locator('#clear-connection-history').click();
  await expect(page.locator('#toast')).toContainText('History could not be cleared');
  expect(await options('#recent-servers')).toHaveLength(2);
  state.clearHistoryError = false;
  await page.locator('#clear-connection-history').click();
  await expect.poll(() => options('#recent-servers')).toEqual([]);
  for (const key of ['configure', 'live-a', 'live-b']) {
    expect(await options(`#recent-databases-${key}`)).toEqual([]);
  }
  await page.locator('#cancel-app-settings').click();
  await expect(page.locator('#server')).toHaveValue('typed-new-server');
  await expect(page.locator('#database')).toHaveValue('typed-new-database');
  await page.reload();
  await expect(page.locator('#recent-servers option')).toHaveCount(0);
});

test('fits setup fields and Run above the fold before switching to live comparison', async ({ page }) => {
  await mockStudio(page);
  await fillTargets(page);
  await expect(page.locator('#live-run')).toHaveText('Run');
  await expect(page.locator('#live-scoreboard')).toBeHidden();
  await expect(page.locator('#live-a [data-live-chart]')).toBeHidden();
  for (const authentication of ['integrated', 'sql']) {
    for (const side of ['a', 'b']) {
      await page.locator(`#live-${side} [name="authentication"]`).selectOption(authentication);
      if (authentication === 'sql') {
        await page.locator(`#live-${side} [name="username"]`).fill('demo-user');
        await page.locator(`#live-${side} [name="secret"]`).fill('test-password-only');
      }
    }
    for (const width of [1280, 1366]) {
      await page.setViewportSize({ width, height: 720 });
      for (const mode of ['query', 'file', 'workload', 'replay']) {
        await page.locator('#live-mode').selectOption(mode);
        if (mode === 'file') await page.locator('#live-sql-file').setInputFiles(upload('demo.sql', 'SELECT 1;'));
        if (mode === 'workload') await page.locator('#live-workload-json').setInputFiles(upload('demo.json',
          JSON.stringify({ workloads: [{ queries: ['SELECT 1;'], threads: 1, iterations: 1 }] })));
        if (mode === 'replay') await page.locator('#live-replay-file').setInputFiles(upload('demo.xml', replayXml));
        await page.evaluate(() => window.scrollTo(0, 0));
        await expect(page.locator('#live-run')).toBeInViewport({ ratio: 1 });
        const clipped = await page.evaluate(() => {
          const footer = document.querySelector('.live-setup-actions').getBoundingClientRect();
          return Array.from(document.querySelectorAll('#live-form input:not([type="file"]), #live-form select, #live-form textarea'))
            .filter(input => input.checkVisibility())
            .map(input => ({ field: input.id || input.name, top: input.getBoundingClientRect().top, bottom: input.getBoundingClientRect().bottom }))
            .filter(rect => rect.top < 0 || rect.bottom > footer.top);
        });
        expect(clipped, `${authentication} ${mode} fields fit ${width}x720 without scrolling or footer overlap`).toEqual([]);
        expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
        if (width === 1366 && authentication === 'sql' && ['query', 'workload'].includes(mode)) {
          await page.screenshot({ path: test.info().outputPath(`live-setup-${mode}.png`), animations: 'disabled' });
        }
      }
    }
  }
  await page.locator('#live-mode').selectOption('query');
  await page.evaluate(() => window.scrollTo(0, 0));
  await page.locator('#live-run').click();
  await expect(page.locator('#live-view')).toHaveAttribute('data-stage', 'monitor');
  await expect(page.locator('#live-query')).toBeHidden();
  await expect(page.locator('#live-a [name="server"]')).toBeHidden();
  await expect(page.locator('#live-run')).toBeHidden();
  await expect(page.locator('#live-a [data-live-chart]')).toBeVisible();
  await expect(page.locator('#live-b [data-live-chart]')).toBeVisible();
  await expect(page.locator('#live-a [data-live-chart]')).toBeInViewport({ ratio: 1 });
  await expect(page.locator('#live-b [data-live-chart]')).toBeInViewport({ ratio: 1 });
  await expect(page.locator('#live-edit')).toBeDisabled();
  expect(await page.evaluate(() => window.scrollY)).toBe(0);
});

test('shows complete setup defaults without clipping field text', async ({ page }) => {
  await mockStudio(page);
  for (const width of [1280, 1366, 1440, 1024, 390]) {
    await page.setViewportSize({ width, height: 720 });
    for (const engine of ['sqlsim', 'sqlpysim']) {
    await page.locator('#live-engine').selectOption(engine);
    const clipped = await page.evaluate(() => {
      const context = document.createElement('canvas').getContext('2d');
      return Array.from(document.querySelectorAll('#live-form input, #live-form select, #live-query'))
        .filter(field => field.checkVisibility() && !['checkbox', 'file', 'password'].includes(field.type))
        .flatMap(field => {
          const style = getComputedStyle(field);
          const text = field.tagName === 'SELECT' ? field.selectedOptions[0].textContent : field.value || field.placeholder;
          context.font = `${style.fontWeight} ${style.fontSize} ${style.fontFamily}`;
          const reserved = field.tagName === 'SELECT' ? 24 : field.type === 'number' ? 18 : 0;
          const available = field.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight) - reserved;
          const required = context.measureText(text).width;
          return required > available || field.scrollHeight > field.clientHeight + 1
            ? [{ field: field.id || field.name, text, required, available, scrollHeight: field.scrollHeight, height: field.clientHeight }]
            : [];
        });
    });
    expect(clipped, `${engine} defaults remain fully readable at ${width}px`).toEqual([]);
  }
}
});

for (const engine of ['sqlsim', 'sqlpysim']) {
  test(`collects and compares runtime diagnostics with shared live options using ${engine}`, async ({ page }) => {
    const state = await mockStudio(page);
    await fillTargets(page);
    await page.locator('#live-engine').selectOption(engine);
    await page.locator('.live-advanced summary').click();
    await page.locator('#live-statistics-source').selectOption('runtime');
    await expect(page.locator('#live-statistics-note')).toContainText('overhead');
    await expect(page.locator('#live-pooling')).toBeDisabled();
    await page.locator('#live-reconnect').check();
    await page.locator('#live-pooling').check();
    await page.locator('#live-prepared').check();
    await page.locator('#live-stop-on-error').uncheck();
    await page.locator('#live-a .live-connection-options summary').click();
    await page.locator('#live-a [name="loginTimeoutSeconds"]').fill('12');
    await page.locator('#live-a [name="retryCount"]').fill('2');
    await page.locator('#live-a [name="readOnlyIntent"]').check();
    await page.locator('#live-a [name="multiSubnetFailover"]').check();
    await page.locator('#live-a [name="certificateHostname"]').fill('sql.example.test');
    if (engine === 'sqlpysim') {
      await expect(page.locator('#live-a [name="applicationName"]')).toBeDisabled();
      await expect(page.locator('#live-prepared-note')).toContainText('ignored');
    } else {
      await page.locator('#live-a [name="applicationName"]').fill('Live diagnostic test');
    }
    await page.locator('#live-run').click();
    await expect.poll(() => state.posts.length).toBe(1);
    expect(state.posts[0]).toMatchObject({
      engine, statisticsSource: 'runtime', reconnect: true, connectionPooling: true,
      preparedStatements: true, stopOnError: false,
      a: {
        loginTimeoutSeconds: 12, retryCount: 2, readOnlyIntent: true,
        multiSubnetFailover: true, certificateHostname: 'sql.example.test',
        applicationName: engine === 'sqlsim' ? 'Live diagnostic test' : null
      },
      b: { loginTimeoutSeconds: 15, retryCount: 0, readOnlyIntent: false,
        multiSubnetFailover: false, certificateHostname: null,
        applicationName: engine === 'sqlsim' ? 'sqlsimstudio' : null }
    });
    const statistics = average => ({ queries: [{
      query: 'SELECT 1;', executions: 4, failures: 0, spids: [61],
      total_elapsed_ms: { avg: average }, server_cpu_ms: { avg: 1 }, logical_reads: { avg: 3 }
    }] });
    for (const [side, average] of [['a', 20], ['b', 10]]) {
      state.pair[side].liveQueryStats = { query_stats: statistics(average) };
    }
    await page.evaluate(() => refreshLiveComparison());
    for (const side of ['a', 'b']) {
      await page.locator(`#live-${side} .live-query-details summary`).click();
      await expect(page.locator(`#live-${side} .query-report-row`)).toContainText('SELECT 1;');
      await expect(page.locator(`#live-${side} .query-report-row`)).toContainText('61');
    }
    state.pair.a.state = 'stopped';
    await page.evaluate(() => refreshLiveComparison());
    await expect(page.locator('#live-a [data-live-query-note]')).toContainText('Partial');
    state.pair = { ...completedPair('pair-1'), statisticsSource: 'runtime' };
    for (const [side, average] of [['a', 20], ['b', 10]]) {
      state.pair[side].engine = engine;
      state.pair[side].result.configuration.query_stats = true;
      state.pair[side].result.configuration.login_timeout = side === 'a' ? 12 : 15;
      state.pair[side].result.configuration.retry_count = side === 'a' ? 2 : 0;
      state.pair[side].result.configuration.application_name = side === 'a' ? 'Live diagnostic test' : 'Other source';
      state.pair[side].result.configuration.read_only_intent = side === 'a';
      state.pair[side].result.configuration.multi_subnet_failover = side === 'a';
      if (engine === 'sqlpysim') state.pair[side].result.configuration.odbc_driver = 'mssql-python';
      state.pair[side].result.query_stats = statistics(average);
    }
    await page.evaluate(() => refreshLiveComparison());
    await page.locator('#live-compare').click();
    await expect(page.locator('#query-comparison-table .query-comparison-row')).toContainText('20.000 ms → 10.000 ms');
    await expect(page.locator('#config-statistics-a')).toContainText('Per-query');
  });
}

for (const statisticsSource of ['runtime', 'query-store']) {
  test(`retains unchanged ${statisticsSource} rows and refreshes changed statistics and new runs`, async ({ page }) => {
    const state = await mockStudio(page);
    state.pair = { ...completedPair('retained-rows'), statisticsSource };
    if (statisticsSource === 'runtime') {
      state.pair.a.result.query_stats = { queries: [{
        query: 'SELECT 1;', executions: 4, spids: [61],
        total_elapsed_ms: { avg: 20 }
      }] };
    } else {
      state.pair.a.queryStore = {
        warning: 'Aggregate deltas may include other sessions.',
        queries: [{
          queryText: 'SELECT 1;', executionCount: 4, executionType: 0,
          averageDurationMs: 20, averageCpuMs: 1, averageLogicalReads: 3
        }]
      };
    }
    await page.evaluate(() => refreshLiveComparison());
    const row = page.locator('#live-a .query-report-row');
    await expect(row).toHaveCount(1);
    const original = await row.elementHandle();
    await page.evaluate(() => refreshLiveComparison());
    expect(await original.evaluate(element => element.isConnected)).toBe(true);

    state.pair.a.state = 'stopped';
    if (statisticsSource === 'query-store') state.pair.a.queryStore.warning = 'Updated warning.';
    await page.evaluate(() => refreshLiveComparison());
    expect(await original.evaluate(element => element.isConnected)).toBe(true);
    await expect(page.locator('#live-a [data-live-query-note]')).toContainText(
      statisticsSource === 'runtime' ? 'Partial' : 'Updated warning.');

    if (statisticsSource === 'runtime') {
      state.pair.a.result.query_stats.queries[0].total_elapsed_ms.avg = 21;
    } else {
      state.pair.a.queryStore.queries[0].averageDurationMs = 21;
    }
    await page.evaluate(() => refreshLiveComparison());
    expect(await original.evaluate(element => element.isConnected)).toBe(false);
    await expect(row).toContainText('21.00 ms');
    const changed = await row.elementHandle();
    state.pair.a.id = 'new-source-run';
    await page.evaluate(() => refreshLiveComparison());
    expect(await changed.evaluate(element => element.isConnected)).toBe(false);
    await expect(row).toContainText('21.00 ms');
    state.pair = emptyPair();
    await page.evaluate(() => refreshLiveComparison());
    await expect(row).toHaveCount(0);
    await expect(page.locator('#live-a [data-live-query-report]')).toHaveClass(/hidden/);
  });
}

test('preserves Query Store deltas through Live A/B Compare export and import', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.locator('.live-advanced summary').click();
  await page.locator('#live-statistics-source').selectOption('query-store');
  await expect(page.locator('#live-statistics-note')).toContainText('other sessions');
  await page.locator('#live-run').click();
  await expect.poll(() => state.posts.length).toBe(1);
  expect(state.posts[0].statisticsSource).toBe('query-store');
  await page.locator('#live-a .live-query-details summary').click();
  await expect(page.locator('#live-a [data-live-query-note]')).toContainText('after this source completes');
  state.pair = { ...completedPair('pair-1'), statisticsSource: 'query-store' };
  for (const [side, duration] of [['a', 20], ['b', 10]]) {
    state.pair[side].queryStore = {
      source: 'aggregate_delta', warning: 'Aggregate deltas may include other sessions.',
      executionCount: 4,
      queries: [1, 2].map(planId => ({
        queryId: 1, planId, executionType: 0, queryText: 'SELECT 1;', executionCount: 2,
        averageDurationMs: duration + (planId === 1 ? -5 : 5),
        averageCpuMs: 1, averageLogicalReads: 3
      }))
    };
  }
  await page.evaluate(() => refreshLiveComparison());
  await expect(page.locator('#live-a .query-report-row')).toHaveCount(1);
  await expect(page.locator('#live-a .query-report-row')).toContainText('20.00 ms');
  await page.locator('#live-compare').click();
  await expect(page.locator('#query-comparison-table .query-comparison-row')).toContainText('20.000 ms → 10.000 ms');
  const downloadPromise = page.waitForEvent('download');
  await page.locator('#export-comparison').click();
  const bundle = JSON.parse(fs.readFileSync(await (await downloadPromise).path(), 'utf8'));
  expect(bundle.baseline.statisticsSource).toBe('query-store');
  expect(bundle.baseline.queryStore.queries).toHaveLength(2);
  await page.reload();
  await page.locator('[data-view="compare"]').click();
  await page.locator('#comparison-result-input').setInputFiles(upload('query-store-pair.json', JSON.stringify(bundle)));
  await expect(page.locator('#query-comparison-table .query-comparison-row')).toContainText('20.000 ms → 10.000 ms');
  bundle.baseline.queryStore.queries[0].averageDurationMs = 'not a measurement';
  await page.locator('#comparison-result-input').setInputFiles(upload('invalid-query-store.json', JSON.stringify(bundle)));
  await expect(page.locator('#toast')).toContainText('invalid Query Store statistics');
});
test('launches distinct sources with shared settings and independent credentials', async ({ page }) => {
  const errors = [];
  page.on('pageerror', error => errors.push(error.message));
  const state = await mockStudio(page);
  for (const side of ['a', 'b']) {
    const server = page.locator(`#live-${side} [name="server"]`);
    await expect(server).toHaveAttribute('placeholder', 'SQL Server name or address');
    await expect(server).toHaveValue('');
  }
  await fillTargets(page);
  await page.locator('#live-a [name="authentication"]').selectOption('sql');
  await page.locator('#live-a [name="username"]').fill('demo-user');
  await page.locator('#live-a [name="secret"]').fill('test-password-only');
  await page.locator('#live-b [name="authentication"]').selectOption('token');
  await expect(page.locator('#live-b [name="username"]')).toBeHidden();
  await page.locator('#live-b [name="secret"]').fill('test-token-only');
  await page.locator('#live-query').fill('SELECT 42;');
  await page.locator('#live-threads').fill('3');
  await page.locator('#live-iterations').fill('20');
  await page.locator('#live-run').click();
  await expect.poll(() => state.posts.length).toBe(1);
  expect(state.posts[0]).toMatchObject({
    query: 'SELECT 42;', threads: 3, iterations: 20, queryTimeoutSeconds: 30, maxRuntimeSeconds: null,
    a: { server: 'alpha', database: 'database-a', authentication: 'sql', username: 'demo-user', secret: 'test-password-only', applicationName: 'sqlsimstudio' },
    b: { server: 'beta', database: 'database-b', authentication: 'token', username: null, secret: 'test-token-only', applicationName: 'sqlsimstudio' }
  });
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
  await expect(page.locator('#live-b [data-live-target]')).toHaveText('beta / database-b');
  await expect(page.locator('#live-a [name="secret"]')).toHaveValue('');
  await expect(page.locator('#live-b [name="secret"]')).toHaveValue('');
  await expect(page.locator('#live-run')).toBeDisabled();
  await expect(page.locator('#live-a [data-live-metric="executions"]')).toHaveText('4');
  expect(await page.evaluate(() => window.__studioRunActive())).toBe(true);

  await page.locator('#live-a [data-live-stop]').click();
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Stopped');
  await expect(page.locator('#live-b [data-live-state]')).toHaveText('Running');
  await expect(page.locator('#live-stop')).toBeEnabled();
  await expect(page.locator('#live-a [name="server"]')).toBeHidden();
  await page.locator('#live-stop').click();
  await expect(page.locator('#live-b [data-live-state]')).toHaveText('Stopped');
  await expect(page.locator('#live-run')).toBeEnabled();
  expect(await page.evaluate(() => window.__studioRunActive())).toBe(false);
  await expect(page.locator('#live-a [name="server"]')).toBeHidden();
    await page.locator('#live-edit').click();
  for (const [side, server] of [['a', 'alpha'], ['b', 'beta']]) {
    await expect(page.locator(`#live-${side} [name="server"]`)).toBeVisible();
    await expect(page.locator(`#live-${side} [name="server"]`)).toBeEnabled();
    await expect(page.locator(`#live-${side} [name="server"]`)).toHaveValue(server);
    await expect(page.locator(`#live-${side} [name="secret"]`)).toHaveValue('');
  }
  await expect(page.locator('#live-query')).toBeVisible();
  await page.locator('#live-a [name="server"]').fill('new-alpha');
  await page.locator('#live-a [name="secret"]').fill('retry-password-only');
  await page.locator('#live-b [name="secret"]').fill('retry-token-only');
  await page.locator('#live-query').fill('SELECT 43;');
  await page.locator('#live-run').click();
  await expect.poll(() => state.posts.length).toBe(2);
  expect(state.posts[1]).toMatchObject({
    query: 'SELECT 43;',
    a: { server: 'new-alpha', secret: 'retry-password-only' },
    b: { server: 'beta', secret: 'retry-token-only' }
  });
  expect(errors).toEqual([]);
});

test('keeps final charts visible and provides explicit edit and return navigation', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.locator('#live-run').click();
  await expect(page.locator('#live-query')).toBeHidden();
  state.pair = completedPair('pair-1');
  await page.evaluate(() => refreshLiveComparison());
  await expect(page.locator('#live-a [data-live-chart]')).toBeVisible();
  await expect(page.locator('#live-query')).toBeHidden();
  await page.locator('#live-edit').click();
  for (const side of ['a', 'b']) {
    await expect(page.locator(`#live-${side} [name="server"]`)).toBeVisible();
    await expect(page.locator(`#live-${side} [name="server"]`)).toBeEnabled();
  }
  await expect(page.locator('#live-query')).toBeVisible();
  await page.evaluate(() => refreshLiveComparison());
  await expect(page.locator('#live-query')).toBeVisible();
  await page.locator('#live-monitor').click();
  await expect(page.locator('#live-query')).toBeHidden();
  await expect(page.locator('#live-a [name="server"]')).toBeHidden();
  await expect(page.locator('#live-b [name="server"]')).toBeHidden();
  await page.reload();
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Completed');
  await expect(page.locator('#live-a [data-live-chart]')).toBeVisible();
  await expect(page.locator('#live-a [name="server"]')).toBeHidden();
  await expect(page.locator('#live-query')).toBeHidden();
});

test('reattaches both cards after refresh and reports independent failures and final metrics', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = {
    id: 'pair-failure', active: false, targetA: 'alpha / db-a', targetB: 'beta / db-b',
    a: { ...emptyRun(), id: 'a', state: 'failed', exitCode: 1, logs: [{ level: 'error', source: 'SQL', message: 'Login failed for test user.' }] },
    b: {
      ...emptyRun(), id: 'b', state: 'completed', exitCode: 0,
      result: { metrics: { total_runtime_seconds: 2, total_query_execution_time_seconds: 1, query_execution_operations: { total: 4 }, errors: { total: 0 } } }
    }
  };
  await page.reload();
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Failed');
  await expect(page.locator('#live-a [data-live-log]')).toContainText('Login failed');
  await expect(page.locator('#live-a [data-live-metric="executions"]')).toHaveText('Not measured');
  await expect(page.locator('#live-b [data-live-state]')).toHaveText('Completed');
  await expect(page.locator('#live-b [data-live-metric="execution"]')).toHaveText('250 ms');
  await expect(page.locator('#live-b [data-live-export]')).toBeEnabled();
  const downloadPromise = page.waitForEvent('download');
  await page.locator('#live-b [data-live-export]').click();
  const download = await downloadPromise;
  expect(JSON.parse(fs.readFileSync(await download.path(), 'utf8'))).toEqual(state.pair.b.result);
});

test('shows launch and polling errors without hiding an active peer', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  state.nextError = 'Source B: The selected authentication mode requires a secret.';
  await page.locator('#live-run').click();
  await expect(page.locator('#live-status')).toContainText('Source B:');
  await expect(page.locator('#live-run')).toBeEnabled();
  state.nextError = null;
  await page.locator('#live-run').click();
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
  state.statusError = true;
  await expect(page.locator('#live-status')).toContainText('503');
  await expect(page.locator('#live-stop')).toBeEnabled();
  expect(await page.evaluate(() => window.__studioRunActive())).toBe(true);
});

test('plots deduplicated throughput samples on shared axes and resets for a new pair', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = { id: 'chart-pair', active: true, a: running('a'), b: running('b') };
  state.pair.a.progress.throughput_per_second = 20;
  state.pair.b.progress.throughput_per_second = 40;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  const chartA = page.locator('#live-a [data-live-chart]');
  const chartB = page.locator('#live-b [data-live-chart]');
  await expect(chartA).toHaveAttribute('data-samples', '1');
  await expect(chartB).toHaveAttribute('data-scale-max', await chartA.getAttribute('data-scale-max'));
  expect(Number(await page.locator('#live-a [data-live-point]').getAttribute('cy')))
    .toBeGreaterThan(Number(await page.locator('#live-b [data-live-point]').getAttribute('cy')));
  await expect(page.locator('#live-throughput-delta')).toHaveText('+100.0%');
  await expect(page.locator('#live-comparison-detail')).toContainText('Provisional');
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(chartA).toHaveAttribute('data-samples', '1');
  state.pair.a.progress.elapsed_seconds = 3;
  state.pair.a.progress.throughput_per_second = 30;
  state.pair.b.progress.elapsed_seconds = 4;
  state.pair.b.progress.throughput_per_second = 60;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(chartA).toHaveAttribute('data-samples', '2');
  await expect(chartB).toHaveAttribute('data-time-max', await chartA.getAttribute('data-time-max'));
  await expect(chartA).toHaveAttribute('data-scale-max', '60');
  await expect(page.locator('#live-a [data-live-line]')).toHaveAttribute('d', /L/);
  await page.evaluate(pair => {
    for (let elapsed = 5; elapsed < 310; elapsed++) {
      pair.a.progress.elapsed_seconds = elapsed;
      pair.b.progress.elapsed_seconds = elapsed;
      applyLiveSnapshot(pair);
    }
  }, state.pair);
  await expect(chartA).toHaveAttribute('data-samples', '300');
  state.pair = { id: 'new-chart-pair', active: true, a: running('a2'), b: running('b2') };
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(chartA).toHaveAttribute('data-samples', '1');
  await expect(chartA).toHaveAttribute('data-scale-max', '2');
});

test('opens a new comparison at the top without moving the page on later updates', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.setViewportSize({ width: 760, height: 600 });
  await page.evaluate(() => window.scrollTo(0, document.body.scrollHeight));
  expect(await page.evaluate(() => window.scrollY)).toBeGreaterThan(100);
  await page.locator('#live-form').evaluate(form => form.requestSubmit());
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
  await expect.poll(() => page.evaluate(() => window.scrollY)).toBe(0);
  await page.evaluate(() => window.scrollTo(0, 300));
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  expect(await page.evaluate(() => window.scrollY)).toBe(300);
});

test('retains a finished source and compares final overall rates without mixing timing bases', async ({ page }) => {
  const state = await mockStudio(page);
  const completed = (id, count, seconds) => ({
    ...emptyRun(), id, state: 'completed', exitCode: 0,
    result: { success: true, execution_elapsed_seconds: 0.25, metrics: {
      total_runtime_seconds: seconds, query_execution_operations: { total: count }, errors: { total: 0 }
    } }
  });
  state.pair = { id: 'finishing-pair', active: true, a: completed('a', 100, 2), b: running('b') };
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-a [data-live-metric="throughput"]')).toHaveText('50');
  await expect(page.locator('#live-comparison-title')).toContainText('other source is still running');
  await expect(page.locator('#live-throughput-delta')).toHaveText('--');
  state.pair.b.progress.elapsed_seconds = 3;
  state.pair.b.progress.throughput_per_second = 100;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-a [data-live-chart]')).toHaveAttribute('data-samples', '1');
  await expect(page.locator('#live-a [data-live-metric="elapsed"]')).toHaveText('2 s');
  state.pair.b = completed('b', 800, 4);
  state.pair.active = false;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-comparison-phase')).toHaveText('Final comparison');
  await expect(page.locator('#live-throughput-delta')).toHaveText('+300.0%');
  await expect(page.locator('#live-b [data-live-metric="throughput"]')).toHaveText('200');
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-b [data-live-chart]')).toHaveAttribute('data-samples', '3');
  await expect(page.locator('#live-throughput-delta')).toHaveText('+300.0%');
  await page.reload();
  await expect(page.locator('#live-throughput-delta')).toHaveText('+300.0%');
  await expect(page.locator('#live-b [data-live-chart]')).toHaveAttribute('data-samples', '1');
});

test('withholds performance verdicts for missing, zero, failed, stopped and cancelled measurements', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = { id: 'guard-pair', active: true, a: running('a'), b: running('b') };
  state.pair.a.progress.throughput_per_second = undefined;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-a [data-live-metric="throughput"]')).toHaveText('--');
  await expect(page.locator('#live-a [data-live-chart]')).toHaveAttribute('data-samples', '0');
  await expect(page.locator('#live-throughput-delta')).toHaveText('--');
  state.pair.a.progress.throughput_per_second = 0;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-comparison-detail')).toContainText('not defined');
  await expect(page.locator('#live-throughput-delta')).toHaveText('--');
  state.pair.b.progress.throughput_per_second = 0;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-comparison-title')).toContainText('Both sources report zero');
  state.pair.a.progress.throughput_per_second = 10;
  state.pair.b.progress.throughput_per_second = 5;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-throughput-delta')).toHaveText('-50.0%');
  for (const partial of [
    { state: 'failed' }, { state: 'stopped' },
    { result: { success: false } },
    { result: { success: true, stop_reason: 'maxruntime', cancelled_executions: 1 } },
    { progress: { ...state.pair.a.progress, failed_executions: 1 } }
  ]) {
    const pair = { ...state.pair, a: { ...state.pair.a, ...partial } };
    await page.evaluate(value => applyLiveSnapshot(value), pair);
    await expect(page.locator('#live-comparison-phase')).toHaveText('Incomplete comparison');
    await expect(page.locator('#live-throughput-delta')).toHaveText('--');
  }
});

test('keeps populated demo visuals readable across themes and narrow windows', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = { id: 'visual-pair', active: true, targetA: 'SQL2025 / AdventureWorksLT', targetB: 'SQL2025-Optimized / AdventureWorksLT', a: running('a'), b: running('b') };
  await page.evaluate(pair => {
    for (let elapsed = 1; elapsed <= 30; elapsed++) {
      pair.a.progress.elapsed_seconds = elapsed;
      pair.a.progress.successful_executions = elapsed * 150;
      pair.a.progress.throughput_per_second = 150 + Math.sin(elapsed / 3) * 12;
      pair.b.progress.elapsed_seconds = elapsed;
      pair.b.progress.successful_executions = elapsed * 300;
      pair.b.progress.throughput_per_second = 300 + Math.sin(elapsed / 4) * 20;
      applyLiveSnapshot(pair);
    }
  }, state.pair);
  for (const width of [1440, 1000, 760, 375, 360]) {
    await page.setViewportSize({ width, height: 1100 });
    const a = await page.locator('#live-a [data-live-chart]').boundingBox();
    const b = await page.locator('#live-b [data-live-chart]').boundingBox();
    if (width > 760) expect(Math.abs(a.y - b.y)).toBeLessThan(2);
    else expect(b.y).toBeGreaterThan(a.y + a.height);
    expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
    await expect(page.locator('#live-throughput-delta')).toBeVisible();
    if (width === 1440 || width === 360) {
      await page.screenshot({ path: test.info().outputPath(`live-demo-${width}.png`), fullPage: true });
    }
  }
  await page.setViewportSize({ width: 1440, height: 1100 });
  for (const theme of ['dark', 'blue', 'green-gold', 'light']) {
    await page.locator('#open-app-settings').click();
    await page.locator('#app-theme').selectOption(theme);
    await page.locator('#apply-app-settings').click();
    const colors = await page.locator('[data-live-line]').evaluateAll(lines =>
      lines.map(line => getComputedStyle(line).stroke));
    expect(colors[0]).not.toBe(colors[1]);
    expect(colors).not.toContain('none');
    await expect(page.locator('#live-a [data-live-chart]')).toHaveAttribute('data-samples', '30');
    if (theme === 'dark') {
      await page.screenshot({ path: test.info().outputPath('live-demo-dark.png'), fullPage: true });
    }
  }
});

test('opens completed Live A/B results in Compare with scoped target differences and unchanged rates', async ({ page }) => {
  const state = await mockStudio(page);
  const compare = page.locator('#live-compare');
  await expect(compare).toBeDisabled();
  await fillTargets(page);
  state.pair = { id: 'final-pair', active: true, a: running('a'), b: running('b') };
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(compare).toBeDisabled();
  state.pair = completedPair();
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(page.locator('#live-throughput-delta')).toHaveText('+100.0%');
  await compare.click();
  await expect(page.locator('#compare-view')).toBeVisible();
  await expect(page.locator('#baseline-run')).toHaveValue('live-final-pair-a');
  await expect(page.locator('#candidate-run')).toHaveValue('live-final-pair-b');
  await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
  await expect(page.locator('#comparison-status-detail')).toContainText('includes setup time');
  await expect(page.locator('#baseline-throughput')).toHaveText('2 exec/sec');
  await expect(page.locator('#candidate-throughput')).toHaveText('4 exec/sec');
  await expect(page.locator('#delta-throughput strong')).toHaveText('+100.0%');
  await page.locator('#show-differences').click();
  await expect(page.locator('#config-target-status')).toHaveText('Intentional');
  await page.locator('[data-view="live"]').click();
  await expect(page.locator('#live-a [name="server"]')).toHaveValue('alpha');
  await compare.click();
  await expect(page.locator('#baseline-run option')).toHaveCount(2);
  expect(state.posts).toHaveLength(0);
  state.pair = completedPair('second-pair');
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await page.locator('[data-view="live"]').click();
  await compare.click();
  await page.locator('#baseline-run').selectOption('live-final-pair-a');
  await expect(page.locator('#comparison-status-title')).toHaveText('Runs are not comparable');
  await expect(page.locator('#comparison-status-detail')).toContainText('target');
  await expect(page.locator('#present-comparison')).toBeDisabled();
  await page.locator('[data-view="live"]').click();
  state.pair.a.result.stop_reason = 'maxruntime';
  state.pair.a.result.cancelled_executions = 1;
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await expect(compare).toBeDisabled();
});

test('round-trips explicit Live A/B comparisons without weakening ordinary import guardrails', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = completedPair();
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await page.locator('#live-compare').click();
  const downloaded = page.waitForEvent('download');
  await page.locator('#export-comparison').click();
  const bundle = JSON.parse(fs.readFileSync(await (await downloaded).path(), 'utf8'));
  expect(bundle.context).toBe('live-ab');
  expect(bundle.deltas.throughput).toEqual({ baseline: 2, candidate: 4, percentChange: 100 });
  const input = page.locator('#comparison-result-input');
  await input.setInputFiles(upload('live-comparison.json', JSON.stringify(bundle)));
  await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
  await expect(page.locator('#delta-throughput strong')).toHaveText('+100.0%');
  const ordinary = { ...bundle };
  delete ordinary.context;
  await input.setInputFiles(upload('ordinary-comparison.json', JSON.stringify(ordinary)));
  await expect(page.locator('#comparison-status-title')).toHaveText('Runs are not comparable');
  await expect(page.locator('#comparison-status-detail')).toContainText('target');
  const changed = structuredClone(bundle);
  changed.candidate.result.configuration.batches = ['SELECT 2;'];
  await input.setInputFiles(upload('changed-workload.json', JSON.stringify(changed)));
  await expect(page.locator('#comparison-status-detail')).toContainText('workload');
  const replay = structuredClone(bundle);
  for (const side of ['baseline', 'candidate']) {
  const result = replay[side].result;
  result.configuration.replay_mode = 'fast';
  result.replay_summary = { result: { events: 4 } };
  result.replay_capture = { queries: [{
    event_type: 'sql_batch_completed', query: 'SELECT 1;', executions: 4,
    databases: [result.configuration.database]
  }] };
  }
  await input.setInputFiles(upload('retargeted-replay.json', JSON.stringify(replay)));
  await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
  await expect(page.locator('#config-workload-a')).toHaveText(await page.locator('#config-workload-b').textContent());
  replay.candidate.result.replay_capture.queries[0].query = 'SELECT 2;';
  await input.setInputFiles(upload('different-replay-sql.json', JSON.stringify(replay)));
  await expect(page.locator('#comparison-status-detail')).toContainText('workload');
  const cancelled = structuredClone(bundle);
  cancelled.candidate.result.cancelled_executions = 1;
  await input.setInputFiles(upload('cancelled.json', JSON.stringify(cancelled)));
  await expect(page.locator('#toast')).toContainText('without cancellations or errors');
});

test('presents the existing Compare screen for both Live A/B and ordinary saved results', async ({ page }) => {
  const state = await mockStudio(page);
  state.pair = completedPair();
  await page.evaluate(pair => applyLiveSnapshot(pair), state.pair);
  await page.locator('#live-compare').click();
  const present = page.locator('#present-comparison');
  const dialog = page.getByRole('dialog', { name: 'Comparison presentation' });
  await present.click();
  await expect(dialog).toBeVisible();
  await expect(page.locator('#baseline-run')).toBeHidden();
  await expect(page.locator('#comparison-status-detail')).toContainText('may differ intentionally');
  for (const [width, height] of [[1440, 900], [1366, 768], [1000, 800], [360, 800]]) {
    await page.setViewportSize({ width, height });
    expect(await dialog.evaluate(element => element.scrollWidth <= element.clientWidth)).toBe(true);
    if (width === 1366 || width === 360) {
      await page.screenshot({ path: test.info().outputPath(`comparison-presentation-${width}.png`), animations: 'disabled' });
    }
  }
  await page.keyboard.press('Escape');
  await expect(dialog).not.toBeVisible();
  await expect(present).toBeFocused();
  await expect(page.locator('#candidate-run')).toHaveValue('live-final-pair-b');
  const result = structuredClone(state.pair.a.result);
  const bundle = { schema: 'sqlsim-comparison', version: 1, baseline: { result }, candidate: { result } };
  await page.locator('#comparison-result-input').setInputFiles(upload('saved.json', JSON.stringify(bundle)));
  await expect(page.locator('#comparison-status-title')).toHaveText('Runs are comparable');
  await present.click();
  await expect(dialog).toBeVisible();
  await expect(page.locator('#delta-throughput strong')).toHaveText('No change');
  await present.click();
  await expect(dialog).not.toBeVisible();
  await expect(page.locator('body')).not.toHaveClass(/comparison-presenting/);
  await present.click();
  await page.evaluate(() => { window.location.hash = '#live'; });
  await expect(dialog).not.toBeVisible();
  await expect(page.locator('#live-view')).toBeVisible();
});

test('keeps Live A/B usable on desktop and narrow browser windows', async ({ page }) => {
  await mockStudio(page);
  for (const mode of ['query', 'file', 'workload', 'replay']) {
    await page.locator('#live-mode').selectOption(mode);
    if (mode === 'workload') {
      await page.locator('#live-workload-json').setInputFiles(upload('workload.json',
        JSON.stringify({ workloads: [{ queries: ['SELECT 1;'], threads: 1, iterations: 1 }] })));
      await expect(page.locator('#live-workload-summary')).toContainText('1 group');
    }
    for (const width of [1440, 1000, 760, 375, 360]) {
      await page.setViewportSize({ width, height: 1000 });
      await expect(page.locator('[data-view="live"]')).toBeVisible();
      await expect(page.locator('#live-run')).toBeVisible();
      await page.evaluate(() => window.scrollTo(0, 0));
      await expect(page.locator('#live-run')).toBeInViewport({ ratio: 1 });
      const a = await page.locator('#live-a').boundingBox();
      const b = await page.locator('#live-b').boundingBox();
      if (width > 760) expect(Math.abs(a.y - b.y)).toBeLessThan(2);
      else expect(b.y).toBeGreaterThan(a.y + a.height);
      expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth),
        `${mode} stays inside ${width}px`).toBe(true);
      if (width === 1440 && ['workload', 'replay'].includes(mode)) {
        await page.screenshot({ path: test.info().outputPath(`live-${mode}.png`), fullPage: true });
      }
    }
  }
});

test('keeps shutdown and stop safeguards armed if the first status request fails after launch', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  state.statusErrorAfterStart = true;
  await page.locator('#live-run').click();
  await expect(page.locator('#live-status')).toContainText('503');
  await expect(page.locator('#live-run')).toBeDisabled();
  await expect(page.locator('#live-stop')).toBeVisible();
  await expect(page.locator('#live-stop')).toBeEnabled();
  expect(await page.evaluate(() => window.__studioRunActive())).toBe(true);
  state.statusError = false;
  await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
  await page.locator('#shutdown-studio').click();
  await expect(page.locator('#shutdown-run-warning')).toBeVisible();
  await page.locator('#cancel-shutdown').click();
  await page.locator('#live-stop').click();
  await expect(page.locator('#live-run')).toBeEnabled();
});

test('opens native pickers through styled upload cards and displays selected inputs', async ({ page }) => {
  const state = await mockStudio(page);
  const scriptName = 'patient_access_query_performance_regression_comparison_scenario.sql';
  for (const [mode, input, name, content, multiple] of [
    ['file', 'live-sql-file', scriptName, 'SELECT 1;', false],
    ['workload', 'live-workload-json', 'shared-workload.json', JSON.stringify({ workloads: [{ queries: ['SELECT 3;'], threads: 1, iterations: 1 }] }), false],
    ['replay', 'live-replay-file', 'capture.xml', replayXml, false]
  ]) {
    await page.locator('#live-mode').selectOption(mode);
    const browse = page.locator(`[data-live-browse="${input}"]`);
    await expect(browse).toBeVisible();
    await expect(page.locator(`#${input}`)).toBeHidden();
    const choosing = page.waitForEvent('filechooser');
    await browse.click();
    const chooser = await choosing;
    expect(chooser.isMultiple()).toBe(multiple);
    await chooser.setFiles(upload(name, content));
    await expect(page.locator(`#${input}-caption`)).toContainText(name);
    await page.setViewportSize({ width: 360, height: 1000 });
    await expect(browse).toBeVisible();
    expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
    await page.setViewportSize({ width: 1440, height: 1000 });
  }
  expect(state.posts).toHaveLength(0);
});

test('reports missing script and replay files through Studio rather than hidden native validation', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  for (const [mode, message] of [
    ['file', 'Choose a SQL script before running.'],
    ['workload', 'Select a workload JSON before running.'],
    ['replay', 'Choose a replay XML file before running.']
  ]) {
    await page.locator('#live-mode').selectOption(mode);
    await page.locator('#live-run').click();
    await expect(page.locator('#live-status')).toHaveText(message);
  }
  expect(state.posts).toHaveLength(0);
});

test('shares SQL script content and GO batches without borrowing Configure state', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.locator('#live-mode').selectOption('file');
  await expect(page.locator('#live-query')).toBeDisabled();
  await expect(page.locator('#live-sql-file')).toBeEnabled();
  const sql = 'SELECT 1;\nGO\nSELECT 2;';
  await page.locator('#live-sql-file').setInputFiles(upload('shared.sql', sql));
  await expect(page.locator('#live-sql-summary')).toContainText('2 batches');
  await page.locator('#live-iterations').fill('3');
  await page.locator('#live-run').click();
  await expect.poll(() => state.posts.length).toBe(1);
  expect(state.posts[0]).toMatchObject({
    mode: 'file', query: null, inputFileName: 'shared.sql', inputContent: sql,
    threads: 1, iterations: 3, replayMode: null, workloadGroups: null
  });
  expect(state.posts[0].a.database).not.toBe(state.posts[0].b.database);
  await expect(page.locator('[data-live-browse="live-sql-file"]')).toBeDisabled();
  await page.locator('#live-stop').click();
  await expect(page.locator('[data-live-browse="live-sql-file"]')).toBeEnabled();
});

for (const engine of ['sqlsim', 'sqlpysim']) {
  test(`runs one shared workload JSON with a read-only preview using ${engine}`, async ({ page }) => {
    const state = await mockStudio(page);
    await fillTargets(page);
    await page.locator('#live-engine').selectOption(engine);
    await page.locator('#live-mode').selectOption('workload');
    await expect(page.locator('#live-threads')).toBeDisabled();
    const panel = page.locator('[data-live-panel="workload"]');
    await expect(panel.locator('input[type="file"]')).toHaveCount(1);
    await expect(panel.getByRole('button', { name: 'Select workload', exact: true })).toBeVisible();
    await expect(panel.getByRole('button', { name: 'Add scripts', exact: true })).toHaveCount(0);
    await page.locator('#live-workload-json').setInputFiles(upload('previous.json',
      JSON.stringify({ workloads: [{ queries: ['SELECT -1;'], threads: 5, iterations: 1 }] })));
    await expect(page.locator('#live-workload-summary')).toContainText('5 connections per source');
    const definition = JSON.stringify({ workloads: [
      { queries: ['SELECT 1;'], threads: 2, iterations: 3, think_time_ms: 25 },
      { queries: ['SELECT 2;', 'SELECT 3;'], threads: 1, iterations: 1, think_time_ms: 0 }
    ] }, null, 2);
    await page.locator('#live-workload-json').setInputFiles(upload('shared.json', definition));
    await expect(page.locator('#live-workload-json-caption')).toHaveText('shared.json');
    await expect(page.locator('#live-workload-preview pre')).toHaveText(definition);
    await expect(panel.locator('.group-threads, .group-iterations, .group-think, .remove-group')).toHaveCount(0);
    await expect(page.locator('#live-workload-summary')).toContainText('3 connections per source');
    await page.locator('#live-run').click();
    await expect.poll(() => state.posts.length).toBe(1);
    expect(state.posts[0]).toMatchObject({
      engine, mode: 'workload', query: null, inputContent: null, threads: 3, iterations: 1,
      workloadGroups: [
        { fileName: 'group-1.sql', content: 'SELECT 1;', threads: 2, iterations: 3, thinkTimeMs: 25 },
        { fileName: 'group-2.sql', content: 'SELECT 2;\nGO\nSELECT 3;', threads: 1, iterations: 1, thinkTimeMs: 0 }
      ]
    });
    await expect(panel.locator('[data-live-browse]')).toBeDisabled();
    await page.locator('#live-stop').click();
    await expect(panel.locator('[data-live-browse]')).toBeEnabled();
  });
}

test('rejects unsupported or invalid workload JSON without retaining a previous definition', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.locator('#live-mode').selectOption('workload');
  await page.locator('#live-workload-json').setInputFiles(upload('valid.json',
    JSON.stringify({ workloads: [{ queries: ['SELECT 1;'], threads: 1, iterations: 1 }] })));
  await expect(page.locator('#live-workload-preview')).toBeVisible();
  for (const [definition, error] of [
    [{ duration_seconds: 10, workloads: [{ queries: ['SELECT 1;'] }] }, 'duration_seconds is not supported'],
    [{ workloads: [{ queries: ['SELECT 1;'] }, { file: 'external.sql' }] }, 'External SQL file paths are not supported'],
    [{ workloads: [{ queries: ['SELECT 1;'], threads: 0 }] }, 'threads must be an integer'],
    [{ workloads: [{ queries: ['SELECT 1;'], iterations: 1.5 }] }, 'iterations must be an integer'],
    [{ workloads: [{ queries: ['SELECT 1;'], think_time_ms: -1 }] }, 'think_time_ms must be an integer'],
    [{ workloads: [{ queries: [''] }] }, 'non-empty SQL strings']
  ]) {
    await page.locator('#live-workload-json').setInputFiles(upload('invalid.json', JSON.stringify(definition)));
    await expect(page.locator('#live-status')).toContainText(error);
    await expect(page.locator('#live-workload-preview')).toBeHidden();
    await expect(page.locator('#live-workload-json-caption')).not.toContainText('valid.json');
  }
  await page.locator('#live-run').click();
  await expect(page.locator('#live-status')).toHaveText('Select a workload JSON before running.');
  expect(state.posts).toHaveLength(0);
});

for (const replayMode of ['fast', 'stress']) {
  test(`shares ${replayMode} replay, leaves target routing to the server, and disables unsupported settings`, async ({ page }) => {
    const state = await mockStudio(page);
    await fillTargets(page);
    await page.locator('#live-runtime').fill('60');
    await page.locator('#live-mode').selectOption('replay');
    await page.locator('#live-replay-mode').selectOption(replayMode);
    await expect(page.locator('#live-runtime')).toBeDisabled();
    if (replayMode === 'fast') await expect(page.locator('#live-threads')).toBeDisabled();
    else await page.locator('#live-threads').fill('3');
    await page.locator('#live-iterations').fill('2');
    await page.locator('#live-replay-file').setInputFiles(upload('shared.xml', replayXml));
    await expect(page.locator('#live-replay-summary')).toContainText('2 recognized');
    await expect(page.locator('#live-replay-summary')).toContainText('2 captured SPIDs');
    await page.locator('#live-run').click();
    await expect.poll(() => state.posts.length).toBe(1);
    expect(state.posts[0]).toMatchObject({
      engine: 'sqlsim', mode: 'replay', replayMode, query: null,
      inputFileName: 'shared.xml', inputContent: replayXml,
      threads: replayMode === 'fast' ? 1 : 3, iterations: 2, maxRuntimeSeconds: null
    });
    await page.locator('#live-stop').click();
  });
}

test('rejects invalid replay and file inputs, and keeps Python replay unavailable', async ({ page }) => {
  const state = await mockStudio(page);
  await fillTargets(page);
  await page.locator('#live-mode').selectOption('file');
  await page.locator('#live-sql-file').setInputFiles(upload('wrong.txt', 'SELECT 1;'));
  await expect(page.locator('#live-status')).toContainText('Choose a .sql file');
  await page.locator('#live-sql-file').setInputFiles(upload('too-large.sql', 'a'.repeat(1_000_001)));
  await expect(page.locator('#live-status')).toContainText('exceeds the 1 MB limit');
  await page.locator('#live-mode').selectOption('replay');
  for (const [content, error] of [
    ['<replay><event>', 'not well-formed XML'],
    ['<replay/>', 'does not contain any'],
    [replayXml.replace(/<event name="sql_batch_completed"/g, '<event name="unsupported"'), 'no sql_batch_completed'],
    [replayXml.replace('studio_original_capture_database</value>', 'other-captured-db</value>'), 'one captured database']
  ]) {
    await page.locator('#live-replay-file').setInputFiles(upload('invalid.xml', content));
    await expect(page.locator('#live-status')).toContainText(error);
    await expect(page.locator('#live-replay-preview')).toBeHidden();
  }
  await page.locator('#live-engine').selectOption('sqlpysim');
  await expect(page.locator('#live-mode')).toHaveValue('file');
  await expect(page.locator('#live-mode option[value="replay"]')).toHaveJSProperty('disabled', true);
  expect(state.posts).toHaveLength(0);
});

test('runs two real source connections, isolates stop, and cleans up both owned processes', async ({ page }) => {
  const executable = process.env.SQLSIMSTUDIO_EXE;
  test.skip(!executable, 'SQLSIMSTUDIO_EXE is required for live backend verification.');
  test.setTimeout(90_000);
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'sqlsimstudio-live-ab-'));
  const bootstrap = path.join(directory, 'bootstrap.url');
  const studio = spawn(executable, ['--no-open', '--bootstrap-file', bootstrap], {
    cwd: path.dirname(executable), windowsHide: true,
    env: { ...process.env, SQLSIMSTUDIO_SETTINGS_DIR: path.join(directory, 'settings') },
    stdio: ['ignore', 'pipe', 'pipe']
  });
  let base;
  let stderr = '';
  studio.stderr.on('data', data => { stderr += data.toString(); });
  studio.stdout.resume();
  const connection = database => ({
    server: process.env.SQLSIMSTUDIO_SERVER || 'localhost',
    database, authentication: 'integrated', trustServerCertificate: true
  });
  const pairRequest = {
    engine: 'sqlsim', query: "WAITFOR DELAY '00:00:06'; SELECT 1;",
    threads: 1, iterations: 1, queryTimeoutSeconds: 15, maxRuntimeSeconds: 20,
    a: connection(process.env.SQLSIMSTUDIO_DATABASE || 'tempdb'),
    b: connection(process.env.SQLSIMSTUDIO_DATABASE_B || 'master')
  };
  const snapshot = async () => (await page.request.get(`${base}/api/live-comparison`)).json();
  const post = (url, data) => page.request.post(`${base}${url}`, { headers: { Origin: base }, data });
  const stop = side => page.request.delete(`${base}/api/live-comparison${side ? `/${side}` : ''}`, { headers: { Origin: base } });
  try {
    await expect.poll(() => fs.existsSync(bootstrap), { timeout: 20_000, message: stderr }).toBe(true);
    const bootstrapUrl = fs.readFileSync(bootstrap, 'utf8').trim();
    base = new URL(bootstrapUrl).origin;
    await page.goto(bootstrapUrl);
    await page.locator('[data-view="live"]').click();

    const invalid = await post('/api/live-comparison', { ...pairRequest, b: { ...pairRequest.b, database: '' } });
    expect(invalid.status()).toBe(400);
    expect((await snapshot()).id).toBeNull();

    for (const [side, target] of [['a', pairRequest.a], ['b', pairRequest.b]]) {
      await page.locator(`#live-${side} [name="server"]`).fill(target.server);
      await page.locator(`#live-${side} [name="database"]`).fill(target.database);
      await page.locator(`#live-${side} [name="trustServerCertificate"]`).check();
    }
    await page.locator('#live-query').fill("WAITFOR DELAY '00:00:03'; SELECT 1;");
    await page.locator('#live-iterations').fill('2');
    await page.locator('.live-advanced summary').click();
    await page.locator('#live-statistics-source').selectOption('runtime');
    for (const [side, timeout] of [['a', '12'], ['b', '14']]) {
      await page.locator(`#live-${side} .live-connection-options summary`).click();
      await page.locator(`#live-${side} [name="loginTimeoutSeconds"]`).fill(timeout);
    }
    await page.locator('#live-stop-on-error').uncheck();
    await page.locator('#live-run').click();
    await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
    await expect(page.locator('#live-b [data-live-state]')).toHaveText('Running');
    await page.reload();
    await expect(page.locator('#live-a [data-live-state]')).toHaveText('Running');
    expect(await page.evaluate(() => window.__studioRunActive())).toBe(true);
    for (const side of ['a', 'b']) {
      await expect(page.locator(`#live-${side} [data-live-state]`)).toHaveText('Completed', { timeout: 15_000 });
      await expect(page.locator(`#live-${side} [data-live-metric="executions"]`)).toHaveText('2');
      await expect(page.locator(`#live-${side} [data-live-metric="errors"]`)).toHaveText('0');
      const rate = await page.locator(`#live-${side} [data-live-metric="throughput"]`).textContent();
      expect(parseFloat(rate)).toBeGreaterThan(0);
      expect(Number(await page.locator(`#live-${side} [data-live-chart]`).getAttribute('data-samples'))).toBeGreaterThan(0);
    }
    await expect(page.locator('#live-comparison-phase')).toHaveText('Final comparison');
    const diagnosed = await snapshot();
    for (const side of ['a', 'b']) {
      expect(diagnosed[side].result.configuration.query_stats).toBe(true);
      expect(diagnosed[side].result.configuration.login_timeout).toBe(side === 'a' ? 12 : 14);
      expect(diagnosed[side].result.configuration.application_name).toBe('sqlsimstudio');
      expect(diagnosed[side].result.configuration.stop_on_error ?? false).toBe(false);
      expect(diagnosed[side].result.query_stats.queries).not.toHaveLength(0);
      expect(diagnosed[side].result.query_stats.queries[0].executions).toBe(2);
      await page.locator(`#live-${side} .live-query-details summary`).click();
      await expect(page.locator(`#live-${side} .query-report-row`)).toContainText('WAITFOR');
    }
    const settingsFile = path.join(directory, 'settings', 'settings.json');
    let preferences = (await page.request.get(`${base}/api/settings`));
    expect(preferences.ok()).toBe(true);
    let recent = (await preferences.json()).recentConnections;
    for (const target of [pairRequest.a, pairRequest.b]) {
      expect(recent).toContainEqual({ server: target.server, database: target.database });
    }
    expect((await page.request.put(`${base}/api/settings`, {
      headers: { Origin: base }, data: { theme: 'royal-blue' }
    })).ok()).toBe(true);
    const probe = {
      ...pairRequest.a, engine: 'sqlsim', mode: 'query', query: 'SELECT 1;',
      threads: 1, iterations: 1, quiet: true, telemetry: 'final', statisticsSource: 'none'
    };
    for (const database of [pairRequest.a.database, pairRequest.b.database, pairRequest.a.database]) {
      const response = await post('/api/connection-test', { ...probe, database });
      expect((await response.json()).success).toBe(true);
    }
    const failed = await post('/api/connection-test', { ...probe, database: `studio_history_missing_${Date.now()}` });
    expect((await failed.json()).success).toBe(false);
    const savedPreferences = await (await page.request.get(`${base}/api/settings`)).json();
    expect(savedPreferences.theme).toBe('royal-blue');
    recent = savedPreferences.recentConnections;
    expect(recent[0]).toEqual({ server: pairRequest.a.server, database: pairRequest.a.database });
    expect(recent).toHaveLength(new Set([pairRequest.a.database, pairRequest.b.database]).size);
    for (const target of JSON.parse(fs.readFileSync(settingsFile, 'utf8')).recentConnections) {
      expect(Object.keys(target).sort()).toEqual(['database', 'server']);
    }
    fs.mkdirSync(`${settingsFile}.tmp`);
    try {
      const response = await post('/api/connection-test', probe);
      const result = await response.json();
      expect(result.success).toBe(true);
      expect(result.warning).toContain('could not save');
    } finally {
      fs.rmdirSync(`${settingsFile}.tmp`);
    }
    await page.screenshot({ path: test.info().outputPath('live-ab-completed.png'), fullPage: true });
    await page.locator('#live-compare').click();
    await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
    await expect(page.locator('#query-comparison-table .query-comparison-row')).toContainText('WAITFOR');
    await page.locator('#present-comparison').click();
    await expect(page.locator('#comparison-presentation-dialog')).toBeVisible();
    await page.screenshot({ path: test.info().outputPath('live-ab-compare-presentation.png'), animations: 'disabled' });
    await page.keyboard.press('Escape');
    await page.locator('[data-view="live"]').click();

    await page.locator('#live-edit').click();
    for (const [side, target] of [['a', pairRequest.a], ['b', pairRequest.b]]) {
      await page.locator(`#live-${side} [name="server"]`).fill(target.server);
      await page.locator(`#live-${side} [name="database"]`).fill(target.database);
      await page.locator(`#live-${side} [name="trustServerCertificate"]`).check();
    }

    for (const [mode, replayMode, expected] of [
      ['file', null, 4], ['workload', null, 6], ['replay', 'fast', 4], ['replay', 'stress', 8]
    ]) {
      await test.step(`execute shared ${mode}${replayMode ? ` ${replayMode}` : ''} on both targets`, async () => {
        await page.locator('#live-mode').selectOption(mode);
        if (mode === 'file') {
          await page.locator('#live-sql-file').setInputFiles(upload('batches.sql', 'SELECT DB_NAME();\nGO\nSELECT @@VERSION;'));
          await page.locator('#live-iterations').fill('2');
        } else if (mode === 'workload') {
          await expect(page.locator('[data-live-panel="workload"] input[type="file"]')).toHaveCount(1);
          await expect(page.locator('#live-workload-files, #live-workload-rows')).toHaveCount(0);
          await page.locator('#live-workload-json').setInputFiles(upload('shared-workload.json',
            JSON.stringify({ workloads: [
              { queries: ['SELECT DB_NAME();'], threads: 2, iterations: 2 },
              { queries: ['SELECT 2;', 'SELECT 3;'], threads: 1, iterations: 1 }
            ] })));
          await expect(page.locator('#live-workload-preview')).toBeVisible();
        } else {
          await page.locator('#live-replay-file').setInputFiles(upload('routed.xml', replayXml));
          await page.locator('#live-replay-mode').selectOption(replayMode);
          await page.locator('#live-iterations').fill('2');
          if (replayMode === 'stress') await page.locator('#live-threads').fill('2');
        }
        const previousId = (await snapshot()).id;
        await page.locator('#live-run').click();
        await expect.poll(async () => (await snapshot()).id).not.toBe(previousId);
        for (const side of ['a', 'b']) {
          await expect(page.locator(`#live-${side} [data-live-state]`)).toHaveText('Completed', { timeout: 15_000 });
          await expect(page.locator(`#live-${side} [data-live-metric="executions"]`)).toHaveText(String(expected));
          await expect(page.locator(`#live-${side} [data-live-metric="errors"]`)).toHaveText('0');
        }
        const current = await snapshot();
        expect(current.mode).toBe(mode);
        expect(current.a.result.configuration.database).toBe(pairRequest.a.database);
        expect(current.b.result.configuration.database).toBe(pairRequest.b.database);
        expect(current.a.result.success).toBe(true);
        expect(current.b.result.success).toBe(true);
        await page.locator('#live-compare').click();
        await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
        await page.locator('[data-view="live"]').click();
        await page.locator('#live-edit').click();
      });
    }

    expect((await post('/api/live-comparison', pairRequest)).status()).toBe(202);
    await expect.poll(async () => {
      const current = await snapshot();
      return [current.a.state, current.b.state];
    }).toEqual(['running', 'running']);
    const started = await snapshot();
    expect(started.a.processId).toBeGreaterThan(0);
    expect(started.b.processId).toBeGreaterThan(0);
    expect(started.a.processId).not.toBe(started.b.processId);
    expect((await post('/api/live-comparison', pairRequest)).status()).toBe(400);
    expect((await post('/api/runs', {})).status()).toBe(400);
    expect((await snapshot()).id).toBe(started.id);
    expect((await stop('a')).status()).toBe(202);
    await expect.poll(async () => (await snapshot()).a.state).toBe('stopped');
    expect((await snapshot()).b.state).toBe('running');
    await expect.poll(async () => (await snapshot()).b.state, { timeout: 15_000 }).toBe('completed');
    const finished = await snapshot();
    expect(finished.active).toBe(false);
    expect(finished.b.result.success).toBe(true);
    expect(finished.b.result.configuration.database).toBe(pairRequest.b.database);

    const failing = { ...pairRequest, query: 'SELECT 1;', a: { ...pairRequest.a, database: 'studio_live_ab_missing_database_9876' } };
    expect((await post('/api/live-comparison', failing)).status()).toBe(202);
    await expect.poll(async () => (await snapshot()).active, { timeout: 15_000 }).toBe(false);
    const independent = await snapshot();
    expect(independent.a.state).toBe('failed');
    expect(independent.b.state).toBe('completed');
    expect(independent.a.logs.some(entry => entry.level === 'error')).toBe(true);

    expect((await post('/api/live-comparison', pairRequest)).status()).toBe(202);
    expect((await stop()).status()).toBe(202);
    await expect.poll(async () => (await snapshot()).active).toBe(false);
    const stopped = await snapshot();
    expect(stopped.a.state).toBe('stopped');
    expect(stopped.b.state).toBe('stopped');

    const ordinary = {
      engine: 'sqlsim', mode: 'query', ...pairRequest.a,
      query: pairRequest.query, threads: 1, iterations: 1,
      quiet: true, stopOnError: true, telemetry: 'live', statisticsSource: 'none'
    };
    expect((await post('/api/runs', ordinary)).status()).toBe(202);
    expect((await post('/api/live-comparison', pairRequest)).status()).toBe(400);
    await page.request.delete(`${base}/api/runs/current`, { headers: { Origin: base } });
    await expect.poll(async () => (await (await page.request.get(`${base}/api/runs/current`)).json()).state).toBe('stopped');

    const pythonDiagnostic = { ...pairRequest, engine: 'sqlpysim', query: 'SELECT 1;',
      iterations: 2, statisticsSource: 'runtime' };
    expect((await post('/api/live-comparison', pythonDiagnostic)).status()).toBe(202);
    await expect.poll(async () => (await snapshot()).active, { timeout: 15_000 }).toBe(false);
    const pythonResults = await snapshot();
    for (const side of ['a', 'b']) {
      expect(pythonResults[side].state).toBe('completed');
      expect(pythonResults[side].result.query_stats.queries[0].executions).toBe(2);
    }

    if (process.env.SQLSIMSTUDIO_QUERYSTORE_DATABASE) {
      await test.step('collect independent Query Store snapshots and hand them to Compare', async () => {
        const request = {
          ...pairRequest, query: 'SELECT COUNT_BIG(*) FROM SalesLT.Customer;', iterations: 2,
          statisticsSource: 'query-store',
          a: connection(process.env.SQLSIMSTUDIO_QUERYSTORE_DATABASE),
          b: connection(process.env.SQLSIMSTUDIO_QUERYSTORE_DATABASE_B || process.env.SQLSIMSTUDIO_QUERYSTORE_DATABASE)
        };
        expect((await post('/api/live-comparison', request)).status()).toBe(202);
        await expect.poll(async () => (await snapshot()).active, { timeout: 15_000 }).toBe(false);
        const collected = await snapshot();
        expect(collected.statisticsSource).toBe('query-store');
        for (const side of ['a', 'b']) {
          expect(collected[side].state, JSON.stringify(collected[side].logs)).toBe('completed');
          expect(collected[side].queryStore.source).toBe('aggregate_delta');
          expect(Array.isArray(collected[side].queryStore.queries)).toBe(true);
          expect(collected[side].queryStore.warning).toContain('aggregated');
        }
        await page.evaluate(() => refreshLiveComparison());
        await page.locator('#live-compare').click();
        await expect(page.locator('#config-statistics-a')).toHaveText('Query Store');
        const downloadPromise = page.waitForEvent('download');
        await page.locator('#export-comparison').click();
        const bundle = JSON.parse(fs.readFileSync(await (await downloadPromise).path(), 'utf8'));
        expect(bundle.baseline.queryStore).toEqual(collected.a.queryStore);
        expect(bundle.candidate.queryStore).toEqual(collected.b.queryStore);
      });
    }

    expect((await post('/api/live-comparison', { ...pairRequest, query: "WAITFOR DELAY '00:00:20'; SELECT 1;", queryTimeoutSeconds: 30, maxRuntimeSeconds: 30 })).status()).toBe(202);
    const owned = await snapshot();
    expect(owned.a.processId).toBeGreaterThan(0);
    expect(owned.b.processId).toBeGreaterThan(0);
    expect((await post('/api/session/shutdown', {})).ok()).toBe(true);
    await expect.poll(() => studio.exitCode, { timeout: 10_000 }).not.toBeNull();
    for (const run of [owned.a, owned.b]) {
      expect(() => process.kill(run.processId, 0)).toThrow();
    }
  } finally {
    if (studio.exitCode === null) {
      if (base) await post('/api/session/shutdown', {}).catch(() => {});
      if (studio.exitCode === null) {
        await new Promise(resolve => {
          const timer = setTimeout(resolve, 5000);
          studio.once('exit', () => { clearTimeout(timer); resolve(); });
        });
      }
      if (studio.exitCode === null) studio.kill();
    }
    fs.rmSync(directory, { recursive: true, force: true });
  }
});
