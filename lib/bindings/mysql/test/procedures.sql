CREATE DATABASE xl_mysql_fixture;
DELIMITER //
CREATE PROCEDURE xl_mysql_fixture.two_sets(IN p INT)
BEGIN SELECT p AS v1; SELECT p + 1 AS v2; END//
CREATE PROCEDURE xl_mysql_fixture.late_error()
BEGIN SELECT 42 AS answer; SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'xl mysql late error'; END//
DELIMITER ;
