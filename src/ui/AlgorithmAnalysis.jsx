import { useEffect, useState } from 'react';
import { ArrowDownRight, ArrowLeft, ArrowRight, ChartNoAxesColumnIncreasing, Clock3, GitBranch, Layers3, RotateCw } from 'lucide-react';
import { postBenchmark } from '../api/client.js';
import './analysis.css';

const metrics = {
  elapsed: { label: 'Run time', unit: 'ms', description: 'Time spent choosing one move.', logBase: 0.001 },
  nodes: { label: 'Nodes', description: 'Positions evaluated or looked up during search.' },
  depth: { label: 'Depth', unit: 'plies', description: 'Deepest completed search. One ply is one move.' },
  hits: { label: 'Cache hits', description: 'Lookups that found a result at a sufficient search depth.' },
  pruned: { label: 'Pruned', description: 'Branches the search skipped.' },
};

const number = new Intl.NumberFormat('en', { maximumFractionDigits: 0 });
const milliseconds = new Intl.NumberFormat('en', { maximumFractionDigits: 3 });

function formatMetric(key, value) {
  const formatted = (key === 'elapsed' ? milliseconds : number).format(value);
  return metrics[key].unit ? formatted + ' ' + metrics[key].unit : formatted;
}

export default function AlgorithmAnalysis({ settings, densityOptions, onBack }) {
  const [config, setConfig] = useState(() => ({ size: settings.size, density: settings.density }));
  const [run, setRun] = useState(config);
  const [benchmark, setBenchmark] = useState(null);
  const [error, setError] = useState('');
  const [loading, setLoading] = useState(true);
  const [metric, setMetric] = useState('elapsed');
  const [logScale, setLogScale] = useState(false);

  useEffect(() => {
    const controller = new AbortController();
    postBenchmark({ size: run.size, obstacleDensity: run.density }, { signal: controller.signal })
      .then(data => {
        if (!controller.signal.aborted) setBenchmark({ ...data, density: run.density });
      })
      .catch(failure => {
        if (!controller.signal.aborted) setError(failure.message);
      })
      .finally(() => {
        if (!controller.signal.aborted) setLoading(false);
      });
    return () => controller.abort();
  }, [run]);

  function runBenchmark(event) {
    event.preventDefault();
    setLoading(true);
    setError('');
    setRun({ ...config });
  }

  const results = benchmark?.results ?? [];
  const fastest = results.reduce((best, result) => !best || result.elapsed < best.elapsed ? result : best, null);
  const deepest = results.reduce((best, result) => !best || result.depth > best.depth ? result : best, null);
  const totalPruned = results.reduce((total, result) => total + result.pruned, 0);
  const canUseLogScale = metric === 'elapsed' || metric === 'nodes' || metric === 'hits' || metric === 'pruned';

  return (
    <section className="algorithm-analysis">
      <button type="button" className="analysis-back" onClick={onBack}><ArrowLeft size={16} /> Menu</button>
      <header className="analysis-header">
        <div>
          <h1>Algorithm Analysis</h1>
          <p>Compare the AI strategies on the same board, then step through the decisions behind the numbers.</p>
        </div>
        <a className="analysis-jump" href="#search-tree">Explore the search tree <ArrowDownRight size={16} /></a>
      </header>

      <section className="analysis-panel benchmark-panel" aria-labelledby="benchmark-heading">
        <div className="analysis-panel-header benchmark-heading">
          <div>
            <h2 id="benchmark-heading"><ChartNoAxesColumnIncreasing size={20} /> Live benchmark</h2>
            <p>One AI move per difficulty from the same generated position.</p>
          </div>
          <form className="benchmark-controls" onSubmit={runBenchmark}>
            <label>Board size
              <select value={config.size} onChange={event => setConfig(value => ({ ...value, size: Number(event.target.value) }))}>
                {[6, 8, 10].map(size => <option key={size} value={size}>{size} × {size}</option>)}
              </select>
            </label>
            <label>Obstacle density
              <select value={config.density} onChange={event => setConfig(value => ({ ...value, density: Number(event.target.value) }))}>
                {!densityOptions.some(([density]) => density === config.density) &&
                  <option value={config.density}>Custom ({Math.round(config.density * 100)}%)</option>}
                {densityOptions.map(([density, label]) =>
                  <option key={density} value={density}>{label} ({Math.round(density * 100)}%)</option>)}
              </select>
            </label>
            <button type="submit" className="analysis-action" disabled={loading}>
              <RotateCw size={15} /> {loading ? 'Running…' : 'Run benchmark'}
            </button>
          </form>
        </div>

        {error && <p className="analysis-error" role="alert">{error}</p>}
        <div className="benchmark-body" aria-busy={loading}>
          {benchmark ? (
            <>
              <div className="analysis-stat-grid">
                <AnalysisStat icon={Clock3} label="Fastest move" value={formatMetric('elapsed', fastest.elapsed)} detail={fastest.difficulty} />
                <AnalysisStat icon={Layers3} label="Deepest search" value={formatMetric('depth', deepest.depth)} detail={deepest.difficulty} />
                <AnalysisStat icon={GitBranch} label="Branches pruned" value={number.format(totalPruned)} detail="Across the benchmark" />
              </div>

              <div className="chart-toolbar">
                <div className="analysis-segments" role="group" aria-label="Benchmark metric">
                  {Object.entries(metrics).map(([key, item]) => (
                    <button type="button" key={key} onClick={() => setMetric(key)} aria-pressed={metric === key}>{item.label}</button>
                  ))}
                </div>
                {canUseLogScale && (
                  <label className="scale-toggle">
                    <input type="checkbox" checked={logScale} onChange={event => setLogScale(event.target.checked)} /> Log scale
                  </label>
                )}
              </div>
              <BenchmarkChart results={results} metric={metric} logarithmic={canUseLogScale && logScale} />
              <p className="benchmark-context">
                {benchmark.size} × {benchmark.size} board · {Math.round(benchmark.density * 100)}% target obstacle density · Seed {benchmark.seed}
              </p>
              <BenchmarkTable results={results} />
            </>
          ) : (
            <p className="benchmark-placeholder" role="status">{loading ? 'Measuring the opening position…' : 'Run the benchmark to see live results.'}</p>
          )}
        </div>
        {benchmark && loading && <span className="analysis-sr-only" role="status">Refreshing benchmark results</span>}
      </section>

      <div className="analysis-visuals">
        <StateSpaceTree />
        <SearchGrowth />
      </div>

      <ComplexityTable />
    </section>
  );
}

function AnalysisStat({ icon: Icon, label, value, detail }) {
  return <div className="analysis-stat"><Icon size={17} aria-hidden="true" /><span>{label}</span><strong>{value}</strong><small>{detail}</small></div>;
}

function BenchmarkChart({ results, metric, logarithmic }) {
  const max = Math.max(...results.map(result => result[metric]));
  const logBase = metrics[metric].logBase ?? 1;
  const transform = value => logarithmic ? Math.log1p(value / logBase) : value;
  const scaleMax = transform(max) || 1;
  const tickFractions = max === 0 ? [0] : metric !== 'elapsed' && max < 3 ? [0, 1] : [0, 0.5, 1];
  const ticks = tickFractions.map(fraction =>
    logarithmic ? Math.expm1(fraction * scaleMax) * logBase : fraction * max);

  return (
    <figure className="benchmark-chart">
      <figcaption>{metrics[metric].description}</figcaption>
      <ul aria-label={metrics[metric].label + ' by difficulty'}>
        {results.map(result => (
          <li key={result.difficulty}>
            <span>{result.difficulty}</span>
            <div className="benchmark-track" aria-hidden="true">
              <div className={'benchmark-bar ' + result.difficulty.toLowerCase()} style={{ width: (100 * transform(result[metric]) / scaleMax) + '%' }} />
            </div>
            <strong>{formatMetric(metric, result[metric])}</strong>
          </li>
        ))}
      </ul>
      <div className="benchmark-axis" aria-hidden="true">
        {ticks.map(tick => <span key={tick}>{formatMetric(metric, tick)}</span>)}
      </div>
    </figure>
  );
}

function BenchmarkTable({ results }) {
  return (
    <details className="benchmark-table">
      <summary>View raw measurements</summary>
      <div className="analysis-table-scroll" tabIndex={0} role="region" aria-label="Benchmark measurements">
        <table aria-label="Raw benchmark measurements">
          <thead><tr><th scope="col">Difficulty</th><th scope="col">Strategy</th><th scope="col">Time</th><th scope="col">Nodes</th><th scope="col">Unique</th><th scope="col">Depth</th><th scope="col">Candidates</th><th scope="col">Cache hits</th><th scope="col">Cache misses</th><th scope="col">Pruned</th></tr></thead>
          <tbody>
            {results.map(row => (
              <tr key={row.difficulty}>
                <th scope="row">{row.difficulty}</th><td>{row.strategy}</td><td>{formatMetric('elapsed', row.elapsed)}</td>
                {['nodes', 'unique', 'depth', 'candidates', 'hits', 'misses', 'pruned'].map(key => <td key={key}>{number.format(row[key])}</td>)}
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </details>
  );
}

function TreeNode({ label, value, tone, state = '' }) {
  return (
    <div className={'tree-node tree-' + tone + ' ' + state}>
      <span>{label}</span>
      <strong>{value}</strong>
    </div>
  );
}

function StateSpaceTree() {
  const [pruning, setPruning] = useState(true);
  const [step, setStep] = useState(0);
  const captions = [
    'Red picks the higher score. Blue responds with the lower score. Leaf scores are from Red’s perspective.',
    'Blue can hold Move A to 7. Red now has an option worth at least 7.',
    pruning
      ? 'Blue can hold Move B to 4. Red already has 7, so the other reply to Move B can be skipped.'
      : 'Blue’s first reply to Move B scores 4. Minimax still evaluates the second reply.',
    pruning
      ? 'Red chooses Move A with a score of 7. Alpha-beta evaluated three of the four leaves.'
      : 'Red chooses Move A with a score of 7. Minimax evaluated all four leaves.',
  ];
  const skipped = pruning && step >= 2;

  return (
    <section className="analysis-panel tree-panel" id="search-tree" aria-labelledby="tree-heading">
      <div className="analysis-panel-header">
        <h2 id="tree-heading"><GitBranch size={20} /> State-space tree</h2>
        <p>Illustrative two-ply search</p>
      </div>
      <div className="analysis-segments tree-mode" role="group" aria-label="Search mode">
        <button type="button" aria-pressed={!pruning} onClick={() => setPruning(false)}>Minimax</button>
        <button type="button" aria-pressed={pruning} onClick={() => setPruning(true)}>Alpha-beta</button>
      </div>
      <div className="state-tree" role="group" aria-label="Red has two moves, each with two possible Blue replies">
        <TreeNode label="Red · MAX" value={step === 3 ? '7' : 'Choose'} tone="red" />
        <div className="tree-fork" aria-hidden="true" />
        <div className="tree-branches">
          <div className="tree-branch">
            <TreeNode label="Blue · MIN" value="Move A" tone="blue" state={step === 3 ? 'tree-best' : ''} />
            <div className="tree-fork" aria-hidden="true" />
            <div className="tree-leaves">
              <TreeNode label="Reply 1" value={step >= 1 ? '7' : '—'} tone="leaf" />
              <TreeNode label="Reply 2" value={step >= 1 ? '9' : '—'} tone="leaf" />
            </div>
          </div>
          <div className="tree-branch">
            <TreeNode label="Blue · MIN" value="Move B" tone="blue" />
            <div className="tree-fork" aria-hidden="true" />
            <div className="tree-leaves">
              <TreeNode label="Reply 1" value={step >= 2 ? '4' : '—'} tone="leaf" />
              <TreeNode label="Reply 2" value={skipped ? 'Pruned' : step === 3 ? '8' : '—'} tone="leaf" state={skipped ? 'tree-pruned' : ''} />
            </div>
          </div>
        </div>
      </div>
      <p className="tree-caption" aria-live="polite">{captions[step]}</p>
      <div className="tree-controls">
        <button type="button" onClick={() => setStep(step - 1)} disabled={step === 0}><ArrowLeft size={15} /> Previous</button>
        <span>Step {step + 1} of {captions.length}</span>
        <button type="button" onClick={() => setStep(step + 1)} disabled={step === captions.length - 1}>Next <ArrowRight size={15} /></button>
      </div>
    </section>
  );
}

function SearchGrowth() {
  const [branching, setBranching] = useState(4);
  const levels = Array.from({ length: 6 }, (_, index) => branching ** (index + 1));
  const maxLog = Math.log10(6 ** 6);

  return (
    <section className="analysis-panel growth-panel" aria-labelledby="growth-heading">
      <div className="analysis-panel-header">
        <h2 id="growth-heading"><Layers3 size={20} /> Search growth</h2>
        <p>Unpruned model with the same number of moves at every position.</p>
      </div>
      <div className="analysis-segments growth-mode" role="group" aria-label="Moves per position">
        {[2, 4, 6].map(value => (
          <button type="button" key={value} aria-pressed={branching === value} onClick={() => setBranching(value)}>{value} moves</button>
        ))}
      </div>
      <figure className="growth-figure">
        <figcaption>Positions at each depth · Log scale</figcaption>
        <ol className="growth-bars">
          {levels.map((count, index) => (
            <li key={index}>
              <span className="growth-column" style={{ '--growth-height': (100 * Math.log10(count) / maxLog) + '%' }}>
                <span className="growth-fill" aria-hidden="true" />
                <strong>{number.format(count)}</strong>
              </span>
              <span className="growth-depth"><span className="analysis-sr-only">Depth </span>{index + 1}</span>
            </li>
          ))}
        </ol>
      </figure>
      <div className="growth-insight">
        <strong>{number.format(levels.at(-1))}</strong>
        <span>positions at depth 6. Each extra ply multiplies the level by {branching}.</span>
      </div>
    </section>
  );
}

function ComplexityTable() {
  return (
    <section className="analysis-panel complexity-panel" aria-labelledby="complexity-heading">
      <div className="analysis-panel-header">
        <h2 id="complexity-heading"><Layers3 size={20} /> Time and space complexity</h2>
        <p><code>b</code> legal moves per position · <code>d</code> plies · <code>V</code> board cells · <code>E</code> neighbor links · <code>M</code> cached positions</p>
      </div>
      <div className="analysis-table-scroll" tabIndex={0} role="region" aria-label="Complexity comparison">
        <table className="complexity-table">
          <thead><tr><th scope="col">Algorithm</th><th scope="col">Time</th><th scope="col">Space</th><th scope="col">What it does</th></tr></thead>
          <tbody>
            <tr><th scope="row">Greedy <small>Easy</small></th><td><code>O(bV)</code></td><td><code>O(V)</code></td><td>Scores each legal move once.</td></tr>
            <tr><th scope="row">Minimax + DP <small>Medium / Hard</small></th><td><code>O(b<sup>d</sup> V)</code></td><td><code>O((bd + M)V)</code></td><td>Searches replies, caches positions, and prunes branches. Medium searches up to six plies.</td></tr>
            <tr><th scope="row">Enclosure planning <small>All difficulties</small></th><td><code>O(b<sup>d</sup> V)</code></td><td><code>O((bd + M)V)</code></td><td>Searches only Red’s move order once territories split.</td></tr>
            <tr><th scope="row">BFS / DFS <small>Board traversal</small></th><td><code>O(V + E)</code></td><td><code>O(V)</code></td><td>BFS finds enclosed regions and Voronoi distances. DFS traces connected territory.</td></tr>
          </tbody>
        </table>
      </div>
      <p className="complexity-summary">
        These are worst-case bounds before search budgets. Pruning and cache reuse reduce work in practice. Space includes copied child boards and cached positions.
      </p>
    </section>
  );
}
