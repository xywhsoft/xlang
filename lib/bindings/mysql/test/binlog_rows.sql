-- Use a fresh disposable MariaDB instance with ROW logging, FULL images
-- and a new binary log. The example counts every change in this log.
CREATE DATABASE xl_shipments;
CREATE TABLE xl_shipments.shipped(id INT PRIMARY KEY, qty INT) ENGINE=InnoDB;
INSERT INTO xl_shipments.shipped VALUES(11,3),(12,7);
UPDATE xl_shipments.shipped SET qty=qty+1 WHERE id=11;

CREATE TABLE xl_shipments.dispatch(
    id INT PRIMARY KEY,
    qty SMALLINT NOT NULL,
    code VARBINARY(64),
    cost DOUBLE NOT NULL,
    weight FLOAT NOT NULL,
    mark MEDIUMINT NOT NULL,
    stage TINYINT NOT NULL,
    amount BIGINT UNSIGNED NOT NULL
) ENGINE=InnoDB;
INSERT INTO xl_shipments.dispatch VALUES
    (11,3,0x410042,9.25,0.5,-3,-7,18446744073709551615),
    (12,7,NULL,1.5,1.25,-2,-1,19);
UPDATE xl_shipments.dispatch SET qty=4,code=0x780079 WHERE id=11;
DELETE FROM xl_shipments.dispatch WHERE id=12;

CREATE TABLE xl_shipments.unsupported_log (id INT PRIMARY KEY, stamp DATETIME, note VARCHAR(8)) ENGINE=InnoDB;
INSERT INTO xl_shipments.unsupported_log VALUES(1,NULL,NULL);
