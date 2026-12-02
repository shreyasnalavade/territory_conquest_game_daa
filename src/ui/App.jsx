import { useEffect, useRef, useState } from 'react';
import { ArrowLeft, BarChart3, BookOpen, Check, ChevronRight, Clock3, Grid3X3, Pause, Play, Settings2, Undo2, X } from 'lucide-react';
import { getState, postAiMove, postMove, postNewGame, postUndo } from '../api/client.js';

import AlgorithmAnalysis from './AlgorithmAnalysis.jsx';

const obstacleDensities=[[.08,'Low'],[.15,'Medium'],[.2,'High']];
const initialSettings={mode:'ai',size:8,density:.15,difficulty:'Medium'};
const timerLabel=seconds=>`${String(Math.floor(seconds/60)).padStart(2,'0')}:${String(seconds%60).padStart(2,'0')}`;
const expectedState=state=>({expectedRevision:state.revision,expectedGameId:state.gameId});

export default function App(){
  const [view,setView]=useState('home');
  const [settings,setSettings]=useState(initialSettings);
  const [game,setGame]=useState(null);
  const [seconds,setSeconds]=useState(0);
  const [paused,setPaused]=useState(false);
  const [thinking,setThinking]=useState(false);
  const [busy,setBusy]=useState(false);
  const [error,setError]=useState('');
  const [sound,setSound]=useState(false);
  const [showSettings,setShowSettings]=useState(false);
  const gameRef=useRef(game);
  const aiRequestRef=useRef(null);
  gameRef.current=game;

  useEffect(()=>{
    if(view!=='game'||paused||!game||game.gameOver)return;
    const id=setInterval(()=>setSeconds(value=>value+1),1000);
    return()=>clearInterval(id);
  },[view,paused,game?.gameId,game?.revision,game?.gameOver]);

  useEffect(()=>{
    if(view!=='game'||paused||!game||game.gameOver||game.mode!=='ai'||game.turn!==2||!game.redMoves.length)return;
    const snapshot=game,controller=new AbortController(),token={gameId:game.gameId,revision:game.revision};
    aiRequestRef.current=token;
    setThinking(true);
    postAiMove(expectedState(snapshot),{signal:controller.signal}).then(next=>{
      const live=gameRef.current;
      if(live&&live.gameId===snapshot.gameId&&live.revision===snapshot.revision)setGame(next);
    }).catch(failure=>{
      if(failure.name==='AbortError')return;
      const live=gameRef.current,serverState=failure.payload?.state;
      if(serverState&&live?.gameId===snapshot.gameId&&live.revision===snapshot.revision){setGame(serverState);return;}
      if(live?.gameId===snapshot.gameId)setError(failure.message);
    }).finally(()=>{if(aiRequestRef.current===token){aiRequestRef.current=null;setThinking(false);}});
    return()=>{controller.abort();if(aiRequestRef.current===token)aiRequestRef.current=null;};
  },[view,paused,game?.gameId,game?.revision,game?.turn,game?.gameOver,game?.mode,game?.redMoves?.length]);

  const startGame=async()=>{
    setBusy(true);setError('');setSeconds(0);setPaused(false);setThinking(false);
    try{
      const next=await postNewGame({mode:settings.mode,size:settings.size,difficulty:settings.difficulty,obstacleDensity:settings.density});
      gameRef.current=next;setGame(next);setView('game');sessionStorage.setItem('territory-conquest-match','active');
    }catch(failure){setError(failure.message);}
    finally{setBusy(false);}
  };

  const playMoveSound=player=>{
    if(!sound)return;
    try{const Audio=window.AudioContext||window.webkitAudioContext,context=new Audio();const oscillator=context.createOscillator(),gain=context.createGain();
      oscillator.type='sine';oscillator.frequency.value=player===1?520:330;gain.gain.setValueAtTime(.03,context.currentTime);gain.gain.exponentialRampToValueAtTime(.001,context.currentTime+.1);
      oscillator.connect(gain);gain.connect(context.destination);oscillator.start();oscillator.stop(context.currentTime+.1);oscillator.onended=()=>context.close();}catch{}
  };

  const makeMove=async cell=>{
    if(!game||busy||thinking||paused)return;
    const snapshot=game;setBusy(true);setError('');
    try{
      const next=await postMove({move:cell,player:snapshot.turn,...expectedState(snapshot)});
      if(gameRef.current?.gameId===snapshot.gameId&&gameRef.current?.revision===snapshot.revision){gameRef.current=next;setGame(next);playMoveSound(snapshot.turn);}
    }catch(failure){
      const serverState=failure.payload?.state;
      if(serverState&&gameRef.current?.gameId===snapshot.gameId){gameRef.current=serverState;setGame(serverState);}
      setError(failure.message);
    }finally{setBusy(false);}
  };

  const undo=async()=>{
    if(!game||busy||thinking)return;
    const snapshot=game;setBusy(true);setError('');
    try{const next=await postUndo(expectedState(snapshot));if(gameRef.current?.gameId===snapshot.gameId&&gameRef.current?.revision===snapshot.revision){gameRef.current=next;setGame(next);}}
    catch(failure){if(failure.payload?.state&&gameRef.current?.gameId===snapshot.gameId){gameRef.current=failure.payload.state;setGame(failure.payload.state);}setError(failure.message);}
    finally{setBusy(false);}
  };

  const resume=async()=>{
    setBusy(true);setError('');
    try{const saved=await getState();const restoredSettings={mode:saved.mode,size:saved.size,density:saved.obstacleDensity,difficulty:saved.difficulty};setSettings(restoredSettings);gameRef.current=saved;setGame(saved);setView('game');}
    catch(failure){setError(failure.message);}
    finally{setBusy(false);}
  };

  const turnText=!game?'':paused?'Game paused':thinking?'Computer thinking…':game.skipped||(
    game.turn===1?'Your turn':game.mode==='ai'?'Computer turn':"Player 2's turn"
  );
  const activeMoves=game?(game.turn===1?game.blueMoves:game.redMoves):[];

  return <main className="shell minimal-shell">
    <header className="topbar minimal-topbar">
      <button className="brand" onClick={()=>{setView('home');setError('');}}><span className="brand-mark"><Grid3X3 size={16}/></span><span>Territory <b>Conquest</b></span></button>
      {view!=='home'&&<nav className="top-links"><button onClick={()=>setView('how')}><BookOpen size={15}/>How to play</button><button onClick={()=>setView('analysis')}><BarChart3 size={15}/>Analysis</button><button onClick={()=>setShowSettings(true)} aria-label="Settings"><Settings2 size={16}/></button></nav>}
      {view==='home'&&<button className="quiet settings-link" onClick={()=>setShowSettings(true)}><Settings2 size={15}/>Settings</button>}
    </header>

    {view==='home'&&<section className="minimal-home"><div className="minimal-title"><span className="eyebrow">A TURN-BASED STRATEGY GAME</span><h1>Territory<br/><em>Conquest</em></h1><p>Expand. Capture. Conquer.</p><button className="primary" onClick={()=>setView('setup')}>Play<ChevronRight size={16}/></button>{sessionStorage.getItem('territory-conquest-match')&&<button className="resume" onClick={resume} disabled={busy}>Resume previous game</button>}{error&&<p className="api-error">{error}</p>}</div><div className="home-links"><button onClick={()=>{setError('');setView('how');}}>How to Play <ArrowLeft className="link-arrow" size={14}/></button><button onClick={()=>{setError('');setView('analysis');}}>Algorithm Analysis <ArrowLeft className="link-arrow" size={14}/></button></div></section>}

    {view==='setup'&&<section className="setup-page"><button className="back" onClick={()=>{setView('home');setError('');}}><ArrowLeft size={15}/> Back</button><div className="setup-panel"><div className="eyebrow">NEW MATCH</div><h1>Game setup</h1><div className="setup-group"><label>Game mode</label><div className="option-row"><Option selected={settings.mode==='ai'} onClick={()=>setSettings(value=>({...value,mode:'ai'}))}>PvAI</Option><Option selected={settings.mode==='pvp'} onClick={()=>setSettings(value=>({...value,mode:'pvp'}))}>PvP</Option></div></div><div className="setup-group"><label>Board size</label><div className="option-row">{[6,8,10].map(size=><Option key={size} selected={settings.size===size} onClick={()=>setSettings(value=>({...value,size}))}>{size} × {size}</Option>)}</div></div>{settings.mode==='ai'&&<div className="setup-group"><label>AI difficulty</label><div className="option-row">{['Easy','Medium','Hard'].map(difficulty=><Option key={difficulty} selected={settings.difficulty===difficulty} onClick={()=>setSettings(value=>({...value,difficulty}))}>{difficulty}</Option>)}</div><p className="setup-hint">Easy uses greedy moves in contested territory. Medium searches up to 6 plies with memoization. Hard can search deeper.</p></div>}<div className="setup-group"><label>Obstacle density</label><div className="option-row">{obstacleDensities.map(([density,label])=><Option key={density} selected={settings.density===density} onClick={()=>setSettings(value=>({...value,density}))}>{label}</Option>)}</div></div>{error&&<p className="api-error">{error}</p>}<button className="primary full" disabled={busy} onClick={startGame}>{busy?'Connecting…':'Start game'}<ChevronRight size={16}/></button></div></section>}

    {view==='game'&&game&&<section className="minimal-game">
      <div className="match-top"><div className="match-meta"><span>{game.mode==='ai'?'PLAYER VS COMPUTER':'PLAYER VS PLAYER'}</span><span>{game.size} × {game.size}{game.mode==='ai'?` · ${game.difficulty.toUpperCase()}`:''} · {Math.round(game.obstacleDensity*100)}% OBSTACLES</span></div><button className="quiet menu-button" onClick={()=>{setView('home');setError('');}}>Return to menu</button></div>
      <div className="score-strip">
        <div className={`score-person ${game.turn===1?'active-blue':''}`}>
          <i/><span>BLUE PLAYER<small>{game.mode==='ai'?'YOU':'PLAYER 1'}{game.scores.blueCaptureBonus>0 && <> · +{game.scores.blueCaptureBonus} CAPTURE</>}</small></span>
          <b>{game.scores.blue}</b>
        </div>
        <span className="score-divider">—</span>
        <div className={`score-person red-person ${game.turn===2?'active-red':''}`}>
          <i/><span>{game.mode==='ai'?'COMPUTER':'RED PLAYER'}<small>{game.mode==='ai'?'AI OPPONENT':'PLAYER 2'}{game.scores.redCaptureBonus>0 && <> · +{game.scores.redCaptureBonus} CAPTURE</>}</small></span>
          <b>{game.scores.red}</b>
        </div>
      </div>
      <div className="turn-status" aria-live="polite"><i className={game.turn===1?'status-blue':'status-red'}/><span>{turnText}</span><span className="game-clock"><Clock3 size={13}/>{timerLabel(seconds)}</span></div>
      {error&&<p className="api-error game-error">{error}</p>}
      <div className="board-wrap"><div className="board minimalist-board" style={{'--size':game.size}}>{game.board.map((cell,index)=>{
        const canHumanAct=!paused&&!busy&&!thinking&&!game.gameOver&&(game.turn===1||game.mode==='pvp');
        const legal=canHumanAct&&activeMoves.includes(index);
        const aiCandidate=thinking&&game.mode==='ai'&&game.redMoves.includes(index);
        return <button key={index} className={`cell ${cell===1?'owned-blue':cell===2?'owned-red':cell===3?'obstacle':''} ${legal?'valid':''} ${aiCandidate?'ai-candidate':''} ${game.lastMove===index?'last-move':''} ${game.captured.includes(index)?'captured':''}`} disabled={!legal} onClick={()=>makeMove(index)} aria-label={`Cell ${index+1}${activeMoves.includes(index)?', valid move':''}`}>
          {cell===1?<span className="player-token">B</span>:cell===2?<span className="player-token">R</span>:cell===3?<span className="wall-icon"/>:legal||aiCandidate?<span className="valid-dot"/>:null}
        </button>;
      })}</div></div>
      <div className="board-legend"><span><i className="legend-blue"/> Blue</span><span><i className="legend-red"/> Red</span><span><i className="legend-empty"/> Unclaimed</span><span><i className="legend-wall"/> Obstacle</span></div>
      <div className="minimal-controls"><button className="control" onClick={()=>{setView('setup');setError('');}}>New game</button><button className="control" onClick={undo} disabled={!game.canUndo||busy||thinking}><Undo2 size={14}/> Undo</button><button className="control" onClick={()=>setPaused(value=>!value)} disabled={game.gameOver||busy||thinking}>{paused?<Play size={14}/>:<Pause size={14}/>} {paused?'Resume':'Pause'}</button></div>
      {game.mode==='ai'&&<details className="ai-details"><summary>AI &amp; Algorithm Details{game.algorithmStats&&<span> · Last move {game.algorithmStats.elapsed.toFixed(1)} ms</span>}</summary><div className="details-grid"><Detail label="Selected algorithm" value={game.algorithmStats?.strategy||'—'}/><Detail label="Search depth" value={game.algorithmStats?.depth??'—'}/><Detail label="Candidate moves" value={game.algorithmStats?.candidates??'—'}/><Detail label="Nodes explored" value={game.algorithmStats?.nodes??'—'}/><Detail label="Unique states" value={game.algorithmStats?.unique??'—'}/><Detail label="Cache hits / misses" value={game.algorithmStats?`${game.algorithmStats.hits} / ${game.algorithmStats.misses}`:'—'}/><Detail label="Alpha-beta pruned" value={game.algorithmStats?.pruned??'—'}/><Detail label="Execution time" value={game.algorithmStats?`${game.algorithmStats.elapsed.toFixed(2)} ms`:'—'}/></div></details>}
      {game.gameOver&&<div className="overlay"><div className="modal minimal-modal"><div className="eyebrow">MATCH COMPLETE</div><h2>{game.winner===0?'Draw':game.winner===1?'Blue wins':'Red wins'}</h2><p>Final score includes capture bonuses. Unclaimed: {game.scores.neutral} · Obstacles: {game.scores.obstacles}</p><div className="final-score"><span>BLUE <b>{game.scores.blue}</b></span><span>RED <b>{game.scores.red}</b></span></div><button className="primary full" onClick={()=>setView('setup')}>Set up another game</button><button className="quiet full" onClick={()=>setView('home')}>Return to menu</button></div></div>}
    </section>}

    {view==='how'&&<section className="content-page minimal-content"><button className="back" onClick={()=>setView('home')}><ArrowLeft size={15}/> Menu</button><div className="eyebrow">QUICK RULES</div><h1>How to play</h1><div className="rules-list"><Rule title="Objective" text="Have the most points when neither player can make a move. Each owned cell is worth one point."/><Rule title="Turns and moves" text="Claim an unclaimed cell orthogonally adjacent to your territory. Diagonal moves are not allowed. If a player has no legal moves, their turn passes while the opponent can still move."/><Rule title="Obstacles and capture" text="Obstacles cannot be entered. Neutral regions connected to the board edge remain unclaimed. An enclosed region is awarded when its boundary touches only one player's territory. Each captured cell earns one extra point, for two points total."/><Rule title="AI strategies" text="Easy uses greedy moves in contested territory. Medium uses six-ply minimax with memoization. Hard uses Voronoi territory estimates and can search deeper. All difficulties plan enclosures once the territories split."/></div></section>}

    {view==='analysis'&&<AlgorithmAnalysis settings={settings} densityOptions={obstacleDensities} onBack={()=>setView('home')}/>}
    <footer className="minimal-footer"><span>Territory Conquest</span><span>Expand. Capture. Conquer.</span></footer>

    {view==='game'&&!game&&<div className="overlay"><div className="modal minimal-modal"><h2>Loading game state…</h2></div></div>}
    {showSettings&&<div className="overlay"><div className="modal minimal-modal"><button className="modal-close" onClick={()=>setShowSettings(false)}><X size={17}/></button><h2>Settings</h2><label className="setting-check"><span>Move sounds</span><input type="checkbox" checked={sound} onChange={event=>setSound(event.target.checked)}/></label><p>Game options are configured before each match.</p><button className="primary full" onClick={()=>setShowSettings(false)}>Done</button></div></div>}
  </main>;
}

function Option({selected,onClick,children}){return <button className={`setup-option ${selected?'selected':''}`} onClick={onClick} aria-pressed={selected}>{selected&&<Check size={13}/>} {children}</button>;}
function Detail({label,value}){return <div className="detail"><span>{label}</span><b>{value}</b></div>;}
function Rule({title,text}){return <article className="rule"><h2>{title}</h2><p>{text}</p></article>;}
