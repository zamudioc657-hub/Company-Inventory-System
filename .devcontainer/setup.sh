#!/usr/bin/env bash
# Runs once when the Codespace is created. Installs build tools and a MariaDB server.
# No passwords are set here; the database user is created later (Level 2.2).
set -e
sudo apt-get update
sudo apt-get install -y cmake ninja-build g++ libsqlite3-dev mariadb-server libmariadb-dev
sudo service mariadb start || true
