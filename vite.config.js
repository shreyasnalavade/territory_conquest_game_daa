import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
const backend={target:'http://127.0.0.1:8080',changeOrigin:true};
const apiProxy=Object.fromEntries(
  ['/new-game','/make-move','/ai-move','/game-state','/undo','/algorithm-stats','/benchmark','/health']
    .map(route=>[route,{...backend}])
);
apiProxy['/api']={...backend,rewrite:path=>path.replace(/^\/api/,'')};
export default defineConfig({plugins:[react()],server:{proxy:apiProxy},preview:{proxy:apiProxy}});
