UPDATE user_secrets SET password_enc = '' WHERE password_enc IS NOT NULL;
