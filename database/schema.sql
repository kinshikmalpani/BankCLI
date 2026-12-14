-- MySQL 8.0.16+; run against an explicitly selected empty database.
CREATE TABLE users (
 id BIGINT PRIMARY KEY AUTO_INCREMENT,
 username VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL UNIQUE,
 password_hash VARCHAR(255) NOT NULL,
 role VARCHAR(8) NOT NULL,
 CONSTRAINT chk_role CHECK (role IN ('CUSTOMER','ADMIN'))
) ENGINE=InnoDB;
CREATE TABLE customers (
 id BIGINT PRIMARY KEY AUTO_INCREMENT,
 user_id BIGINT NOT NULL UNIQUE,
 full_name VARCHAR(100) NOT NULL,
 FOREIGN KEY (user_id) REFERENCES users(id)
) ENGINE=InnoDB;
CREATE TABLE account_types (
 id INT PRIMARY KEY,
 name VARCHAR(16) NOT NULL UNIQUE,
 minimum_paise BIGINT NOT NULL,
 overdraft_paise BIGINT NOT NULL,
 CHECK (minimum_paise >= 0 AND overdraft_paise >= 0),
 CHECK ((id=1 AND name='SAVINGS' AND overdraft_paise=0) OR
        (id=2 AND name='CURRENT' AND minimum_paise=0))
) ENGINE=InnoDB;
CREATE TABLE accounts (
 id BIGINT PRIMARY KEY AUTO_INCREMENT,
 customer_id BIGINT NOT NULL,
 type_id INT NOT NULL,
 balance_paise BIGINT NOT NULL,
 frozen BOOLEAN NOT NULL DEFAULT FALSE,
 created_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
 FOREIGN KEY (customer_id) REFERENCES customers(id),
 FOREIGN KEY (type_id) REFERENCES account_types(id),
 CHECK (frozen IN (0,1)),
 CHECK (type_id <> 1 OR balance_paise >= 0),
 INDEX idx_customer_accounts (customer_id,id)
) ENGINE=InnoDB;
CREATE TABLE transactions (
 id BIGINT PRIMARY KEY AUTO_INCREMENT,
 actor_user_id BIGINT NOT NULL,
 source_account_id BIGINT NULL,
 destination_account_id BIGINT NULL,
 kind VARCHAR(10) NOT NULL,
 amount_paise BIGINT NOT NULL,
 created_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
 FOREIGN KEY (actor_user_id) REFERENCES users(id),
 FOREIGN KEY (source_account_id) REFERENCES accounts(id),
 FOREIGN KEY (destination_account_id) REFERENCES accounts(id),
 CHECK (amount_paise > 0),
 CHECK ((kind='DEPOSIT' AND source_account_id IS NULL AND destination_account_id IS NOT NULL) OR
        (kind='WITHDRAWAL' AND source_account_id IS NOT NULL AND destination_account_id IS NULL) OR
        (kind='TRANSFER' AND source_account_id IS NOT NULL AND destination_account_id IS NOT NULL AND source_account_id<>destination_account_id)),
 INDEX idx_source_history (source_account_id,id),
 INDEX idx_destination_history (destination_account_id,id),
 INDEX idx_transaction_time (created_at,id)
) ENGINE=InnoDB;
