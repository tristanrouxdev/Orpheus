# Relais collaboratif Orpheus (Cloudflare Workers + KV)

Héberge gratuitement (plan Free Cloudflare, sans carte bancaire) la synchronisation des playlists collaboratives Orpheus.

## Déploiement en 4 commandes

```bash
cd server/collab-worker
npm install
npx wrangler login
npx wrangler kv namespace create PLAYLISTS
# Copiez l'id retourné dans wrangler.toml (ligne id = "...")
npx wrangler deploy
```

Une fois déployé, collez l'URL HTTPS obtenue (ex. `https://orpheus-collab.<votre-compte>.workers.dev`) dans **Orpheus → Paramètres → Playlists collaboratives**, puis appuyez sur **Tester la connexion**.

## Tests locaux

```bash
npm test
npm run dev
```
