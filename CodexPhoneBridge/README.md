# Codex Phone Bridge

Private Windows bridge for monitoring and replying to a Codex task from a paired Android phone over Tailscale.

The project is intentionally separate from all OpenXG2 projects. The first milestone uses a fake task adapter so the bridge, phone protocol, reconnect behavior, and security can be tested before Codex integration is enabled.

## Development

Requirements:

- Node.js 24 or newer
- Tailscale, only when testing phone access

Install dependencies and run the initial checks:

```powershell
npm install
npm test
npm run build
```

Start the local bridge:

```powershell
npm run dev
```

The first endpoint is available only on the local machine at `http://127.0.0.1:8787/api/v1/health`.
