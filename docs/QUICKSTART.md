# Guía rápida — Detoprox 1.0

## 1. Crea tu primera app

```bash
dpx new facturacion mi_negocio.dpx
dpx studio mi_negocio.dpx
```

- **Studio (editor + diseñador + vista previa):** `http://localhost:3000/studio`
- **Panel de operación:** `http://localhost:3000/`
- **Documentación OpenAPI interactiva:** `http://localhost:3000/docs`
- **Cliente TypeScript:** `http://localhost:3000/client.ts`

## 2. Crea usuarios y contraseñas

```bash
dpx users add admin mi_negocio.dpx --role admin --password
dpx users add ventas1 mi_negocio.dpx --role ventas --password --expires-days 90
dpx users list mi_negocio.dpx
```

## 3. Valida y formatea

```bash
dpx check mi_negocio.dpx
dpx fmt mi_negocio.dpx --write
```

## 4. Genera `.dpx` con IA

Con una clave OpenAI-compatible:

```bash
export DPX_AI_KEY="sk-..."
dpx ask "Sistema de taller mecánico con clientes, vehículos, órdenes de trabajo y repuestos" -o taller.dpx
```

O sin conexión / con cualquier chat web:

```bash
dpx prompt > guia.md
```

## 5. Opera con seguridad

```bash
dpx run mi_negocio.dpx --backup-every 24 --backup-keep 14 --private-schema
dpx backup mi_negocio.dpx
dpx audit mi_negocio.dpx --limit 50
```

Para publicar en Internet usa un proxy HTTPS como Caddy o Nginx; ver [DEPLOY.md](DEPLOY.md).
