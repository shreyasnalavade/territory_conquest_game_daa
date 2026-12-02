const base = '/api';

export class ApiError extends Error {
  constructor(message,status,payload){super(message);this.name='ApiError';this.status=status;this.payload=payload;}
}

async function request(path,{method='GET',body,signal}={}){
  let response;
  try{
    response=await fetch(`${base}${path}`,{
      method,signal,headers:body?{'Content-Type':'application/json'}:undefined,
      body:body?JSON.stringify(body):undefined,
    });
  }catch(error){
    if(error.name==='AbortError')throw error;
    throw new ApiError('Cannot reach the C++ game server. Start the backend and try again.',0,null);
  }
  let payload;
  try{payload=await response.json();}catch{throw new ApiError('The C++ server returned an invalid response.',response.status,null);}
  if(!response.ok)throw new ApiError(payload.error||`Request failed (${response.status}).`,response.status,payload);
  return payload;
}

export const getState=options=>request('/game-state',options);
export const getStats=options=>request('/algorithm-stats',options);
export const postNewGame=body=>request('/new-game',{method:'POST',body});
export const postMove=body=>request('/make-move',{method:'POST',body});
export const postAiMove=(body,options={})=>request('/ai-move',{...options,method:'POST',body});
export const postUndo=body=>request('/undo',{method:'POST',body});
export const postBenchmark=(body,options={})=>request('/benchmark',{...options,method:'POST',body});
