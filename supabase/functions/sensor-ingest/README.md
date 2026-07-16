# sensor-ingest Edge Function

M5Stack(equipment-01)からのセンサー特徴量・ハートビートを受け取り、
共有シークレットを検証したうえで `service_role` 権限でPostgresに書き込む。

## デプロイ

Supabase CLIを使う([Supabase CLIセットアップ](https://supabase.com/docs/guides/cli)済み前提):

```bash
supabase login
supabase link --project-ref <your-project-ref>

# 認証用の共有シークレットを設定(M5Stack側の DEVICE_SHARED_SECRET と同じ値にする)
supabase secrets set DEVICE_SHARED_SECRET=<ランダムな文字列>

supabase functions deploy sensor-ingest --no-verify-jwt
```

- `--no-verify-jwt` を指定する理由: このFunctionはSupabaseのユーザー認証(JWT)ではなく、
  独自の共有シークレット(`x-device-secret` ヘッダ)で認証するため。
- `SUPABASE_URL` / `SUPABASE_SERVICE_ROLE_KEY` はSupabaseがEdge Function実行環境に
  自動的に注入するため、手動設定は不要。

## DBスキーマの適用

`poc/db/schema.sql` をSupabase Studio の SQL Editor で実行する([poc/db/README.md](../../../poc/db/README.md)参照)。

## 動作確認

```bash
EDGE_FUNCTION_URL="https://<project-ref>.supabase.co/functions/v1/sensor-ingest" \
X_DEVICE_SECRET="<設定したシークレット>" \
../../../poc/scripts/test-ingest.sh
```

- `sensor_readings` / `device_heartbeats` テーブルにレコードが追加されることを
  Supabase Studio のTable Editorで確認する。
- 不正なシークレットで実行した場合に `401` が返ることも確認しておく。
