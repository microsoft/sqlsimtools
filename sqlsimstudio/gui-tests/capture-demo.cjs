const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { chromium, expect } = require('@playwright/test');

const studioRoot = path.resolve(__dirname, '..');
const studioExecutable = path.join(studioRoot, 'build', 'win-x64', 'sqlsimstudio.exe');
const frameDirectory = path.resolve(process.argv[2] || path.join(studioRoot, 'build', 'demo-gif-frames'));
const videoPath = process.argv[3] && path.resolve(process.argv[3]);
const replayVideoPath = videoPath && path.join(path.dirname(videoPath), `${path.basename(videoPath, path.extname(videoPath))}-replay.webm`);
const replayFixture = path.join(__dirname, 'fixtures', 'replay-comparison.xml');
const query = `WAITFOR DELAY '00:00:00.200';
SELECT category, SUM(quantity) AS units
FROM (VALUES ('Bikes', 12), ('Bikes', 8),
             ('Helmets', 24), ('Bottles', 36)) AS sales(category, quantity)
GROUP BY category;`;
const frames = [];

async function setTheme(page, theme) {
  await page.locator('#open-app-settings').click();
  await page.locator('#app-theme').selectOption(theme);
  await page.locator('#apply-app-settings').click();
  await expect(page.locator('html')).toHaveAttribute('data-theme-preference', theme);
}

async function configureQuery(page) {
  await page.locator('[data-view="configure"]').click();
  await page.locator('[data-mode="query"]').click();
  await page.locator('#server').fill('lpc:localhost');
  await page.locator('#database').fill('tempdb');
  await page.locator('#authentication').selectOption('integrated');
  await page.locator('#query-text').fill(query);
  await page.locator('#query-mode .simple-threads').fill('2');
  await page.locator('#query-mode .simple-iterations').fill('20');
  await page.locator('#max-runtime').fill('8');
  await page.locator('#statistics-source').selectOption('none');
  await page.locator('#telemetry-mode').selectOption('live');
}

async function capture(page, name, caption, duration, recording) {
  if (!recording) return;
  if (videoPath) await page.screencast.showChapter(caption);
  await page.waitForTimeout(700);
  await page.screenshot({ path: path.join(frameDirectory, `${name}.png`) });
  frames.push({ file: `${name}.png`, duration });
}

async function scenario(page, recording) {
  await page.emulateMedia({ colorScheme: 'light' });
  if (!recording) {
    await setTheme(page, 'system');
    await configureQuery(page);
  }
  if (recording) {
    await page.screenshot({ path: path.join(frameDirectory, 'poster.png') });
  }
  await capture(page, '00-configure', 'Configure a read-only query and runtime duration', 2600, recording);
  await page.locator('#open-app-settings').click();
  await capture(page, '01-system-theme', 'Use your system appearance or choose an accent theme', 2200, recording);
  await page.locator('#app-theme').selectOption('system');
  await page.locator('#apply-app-settings').click();
  await page.emulateMedia({ colorScheme: 'dark' });
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
  await capture(page, '02-system-dark', 'System appearance follows the operating system', 2400, recording);
  await page.emulateMedia({ colorScheme: 'light' });
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'light');

  await page.locator('#run-workload').click();
  await expect(page.locator('#run-state-label')).toHaveText('Running...', { timeout: 15000 });
  await expect.poll(async () => Number((await page.locator('#execution-count').innerText()).replaceAll(',', ''))).toBeGreaterThan(0);
  await capture(page, '03-monitor', 'Watch real progress from two concurrent connections', 2800, recording);
  await page.locator('#stop-run').filter({ hasText: 'View results' }).waitFor({ timeout: 30000 });
  await page.locator('#stop-run').click();
  await expect(page.locator('#result-status-title')).toHaveText('Run completed successfully');
  await expect(page.locator('#result-executions')).toHaveText('40');
  await expect(page.locator('#result-errors')).toHaveText('0');
  await capture(page, '04-results', 'Review completed executions, timing, and throughput', 2800, recording);

  await page.locator('[data-view="live"]').click();
  if (await page.locator('#live-edit').isVisible()) await page.locator('#live-edit').click();
  await page.locator('#live-mode').selectOption('query');
  await page.locator('#live-query').fill(query);
  await page.locator('#live-engine').selectOption('sqlsim');
  await page.locator('#live-threads').fill('2');
  await page.locator('#live-iterations').fill('30');
  await page.locator('#live-runtime').fill('10');
  for (const side of ['a', 'b']) {
    await page.locator(`#live-${side} [name="server"]`).fill('lpc:localhost');
    await page.locator(`#live-${side} [name="database"]`).fill('tempdb');
    await page.locator(`#live-${side} [name="authentication"]`).selectOption('integrated');
    await page.locator(`#live-${side} [name="trustServerCertificate"]`).check();
  }
  await capture(page, '05-live-setup', 'Live A/B setup: both sources use the same local demo target', 2600, recording);
  await page.locator('#live-run').click();
  for (const side of ['a', 'b']) {
    await expect(page.locator(`#live-${side} [data-live-state]`)).toHaveText('Running', { timeout: 15000 });
    await expect.poll(async () => Number(await page.locator(`#live-${side} [data-live-chart]`).getAttribute('data-samples'))).toBeGreaterThan(0);
  }
  await capture(page, '06-live-monitor', 'Two real runs side by side, on the same local demo target', 3200, recording);
  for (const side of ['a', 'b']) {
    await expect(page.locator(`#live-${side} [data-live-state]`)).toHaveText('Completed', { timeout: 30000 });
    await expect(page.locator(`#live-${side} [data-live-metric="executions"]`)).toHaveText('60');
    await expect(page.locator(`#live-${side} [data-live-metric="errors"]`)).toHaveText('0');
    expect(parseFloat(await page.locator(`#live-${side} [data-live-metric="throughput"]`).innerText())).toBeGreaterThan(0);
  }
  await expect(page.locator('#live-comparison-phase')).toHaveText('Final comparison');
  await capture(page, '07-live-results', 'Actual final measurements, not a performance benchmark', 3000, recording);
  await page.locator('#live-compare').click();
  await expect(page.locator('#comparison-status-title')).toHaveText('Shared Live A/B workload');
  await capture(page, '08-compare', 'Compare both completed results using the shared workload', 2800, recording);
  await page.locator('[data-view="configure"]').click();
  await setTheme(page, 'royal-blue');
  await capture(page, '09-accent-theme', 'Choose an accent theme without changing the workload', 2200, recording);
}

async function replayScenario(page, recording) {
  await page.locator('[data-view="configure"]').click();
  await page.locator('[data-mode="query"]').click();
  await page.locator('#max-runtime').fill('');
  await page.locator('[data-mode="replay"]').click();
  await expect(page.locator('#max-runtime')).toBeDisabled();
  await capture(page, '10-replay-upload', 'XEvent replay: convert .xel to replay XML, then load the .xml file', 2600, recording);
  await page.locator('#replay-file-input').setInputFiles(replayFixture);
  await expect(page.locator('#replay-preflight')).toBeVisible();
  await expect(page.locator('#replay-event-count')).toHaveText('4');
  await expect(page.locator('#replay-recognized-count')).toHaveText('4');
  await expect(page.locator('#replay-skipped-count')).toHaveText('0');
  await expect(page.locator('#replay-session-count')).toHaveText('2');
  await page.locator('#replay-preflight').scrollIntoViewIfNeeded();
  await capture(page, '11-replay-preview', 'Review the sample capture: SQL, event counts, and captured SPIDs', 3200, recording);
  await page.locator('#replay-mode-select').selectOption('stress');
  await page.locator('#replay-threads').fill('2');
  await expect(page.locator('#total-threads')).toHaveText('2');
  await page.locator('.replay-shape').evaluate(element => element.scrollIntoView({ block: 'center' }));
  await capture(page, '12-replay-modes', 'Choose Load stress, or Session order to preserve each session event order', 2600, recording);
  await page.locator('#replay-mode-select').selectOption('fast');
  await page.locator('#replay-iterations').fill('1');
  await page.locator('#replay-diagnostics').check();
  await expect(page.locator('#statistics-source')).toHaveValue('runtime');
  await capture(page, '12a-replay-diagnostics', 'Use Session order and collect per-query performance for original-versus-replay results', 2600, recording);
  await page.locator('#run-workload').click();
  await page.locator('#stop-run').filter({ hasText: 'View results' }).waitFor({ timeout: 30000 });
  await expect(page.locator('#run-state-label')).toHaveText('Run completed');
  await expect(page.locator('#progress-count')).toHaveText('4 / 4');
  await capture(page, '13-replay-completed', 'Run the replay against the test target and verify completed events', 2400, recording);
  await page.locator('#stop-run').click();
  await expect(page.locator('#result-status-title')).toHaveText('Run completed successfully');
  await expect(page.locator('#result-executions')).toHaveText('4');
  await expect(page.locator('#result-errors')).toHaveText('0');
  await capture(page, '14-replay-results', 'Replay results: four successful events, zero errors', 2800, recording);
  const comparison = page.locator('#result-replay-comparison-panel');
  await expect(comparison).toBeVisible();
  await expect(page.locator('#replay-comparison-table .replay-comparison-row')).toHaveCount(3);
  await expect(page.locator('#replay-original-outcomes')).toContainText('4 ok');
  await expect(page.locator('#replay-result-outcomes')).toContainText('4 ok');
  await expect(page.locator('#replay-comparison-table')).not.toContainText('Not captured');
  await expect(page.locator('#replay-comparison-table')).not.toContainText('Enable diagnostics');
  await comparison.scrollIntoViewIfNeeded();
  await capture(page, '15-replay-comparison', 'Inspect original sample XEvent metrics versus measured replay performance', 4400, recording);
}

async function main() {
  if (!fs.existsSync(studioExecutable)) throw new Error(`Build Studio first: ${studioExecutable}`);
  if (!fs.existsSync(replayFixture)) throw new Error(`Missing sample replay capture: ${replayFixture}`);
  if (fs.existsSync(frameDirectory) && fs.readdirSync(frameDirectory).length) {
    throw new Error(`Use an empty frame directory: ${frameDirectory}`);
  }
  fs.mkdirSync(frameDirectory, { recursive: true });
  const temporaryDirectory = fs.mkdtempSync(path.join(os.tmpdir(), 'sqlsimstudio-demo-'));
  const bootstrapFile = path.join(temporaryDirectory, 'bootstrap.txt');
  const studio = spawn(studioExecutable, ['--no-open', '--bootstrap-file', bootstrapFile], {
    cwd: path.dirname(studioExecutable),
    env: { ...process.env, SQLSIMSTUDIO_SETTINGS_DIR: path.join(temporaryDirectory, 'settings') },
    windowsHide: true,
    stdio: ['ignore', 'ignore', 'pipe']
  });
  studio.stderr.on('data', chunk => process.stderr.write(chunk));
  let browser;
  let page;
  let recording = false;
  try {
    const deadline = Date.now() + 20000;
    while (!fs.existsSync(bootstrapFile)) {
      if (Date.now() > deadline || studio.exitCode !== null) throw new Error('Studio did not create its bootstrap file.');
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    browser = await chromium.launch({ channel: 'msedge', headless: false });
    page = await browser.newPage({ viewport: { width: 1440, height: 900 }, deviceScaleFactor: 1 });
    await page.goto(fs.readFileSync(bootstrapFile, 'utf8').trim());
    await page.waitForSelector('#runtime-status:not(.offline)');
    const health = await (await page.request.get(new URL('/api/health', page.url()).href)).json();
    console.log(`Capturing sqlsim Studio ${health.version}`);
    expect(await page.evaluate(() => document.visibilityState)).toBe('visible');
    await scenario(page, false);
    await replayScenario(page, false);
    console.log('Dry run passed: 40 query executions, 60 per Live A/B source, and 4 replay events, zero errors.');
    for (const [runScenario, outputPath] of [[scenario, videoPath], [replayScenario, replayVideoPath]]) {
      await page.reload();
      await setTheme(page, 'system');
      await configureQuery(page);
      expect(await page.evaluate(() => document.visibilityState)).toBe('visible');
      try {
        const recordingStartedAt = Date.now();
        if (outputPath) {
          await page.screencast.start({ path: outputPath, size: { width: 1440, height: 900 } });
          recording = true;
          await page.screencast.showActions();
        }
        await runScenario(page, true);
        if (recording && Date.now() - recordingStartedAt >= 60000) {
          throw new Error('Walkthrough chapter exceeded one minute; shorten the scenario.');
        }
      } finally {
        if (recording) {
          await page.screencast.stop();
          recording = false;
        }
      }
    }
    fs.writeFileSync(path.join(frameDirectory, 'frames.json'), JSON.stringify(frames, null, 2));
    console.log(`Capture passed: ${frames.length} real UI frames in ${frameDirectory}`);
  } finally {
    try {
      if (recording) await page.screencast.stop();
    } finally {
      try {
        if (page) {
          const origin = new URL(page.url()).origin;
          const response = await page.request.post(`${origin}/api/session/shutdown`, { headers: { Origin: origin } });
          if (!response.ok()) throw new Error(`Studio shutdown failed: HTTP ${response.status()}`);
        }
      } finally {
        if (browser) await browser.close();
        if (studio.exitCode === null) studio.kill();
        fs.rmSync(temporaryDirectory, { recursive: true, force: true });
      }
    }
  }
}

main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
