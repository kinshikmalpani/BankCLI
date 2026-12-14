-- Fictional simulation policies. Credentials and fictional customer Avery Example
-- are created atomically by bankcli --init-demo with Argon2id hashes.
INSERT INTO account_types(id,name,minimum_paise,overdraft_paise) VALUES
 (1,'SAVINGS',50000,0),
 (2,'CURRENT',0,1000000);
