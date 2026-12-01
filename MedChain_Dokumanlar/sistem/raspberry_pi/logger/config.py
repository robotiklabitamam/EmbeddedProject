# MedChain logger ayarlari (raspberry_pi/README.md bolum 1 "Ayar tablosu")
BROKER_HOST = "localhost"            # logger Pi'nin kendisinde calisir
BROKER_PORT = 1883
TOPIC = "medchain/#"
CLIENT_ID = "medchain-logger"
DB_PATH = "/var/lib/medchain/medchain.db"

# Kayit politikasi (bolum 7.3)
STATS_EVERY_S = 60          # stats sadece dakikada bir
COMMIT_EVERY_N = 50         # her 50 kayitta veya ...
COMMIT_EVERY_S = 2.0        # ... 2 s'de bir commit
SUMMARY_EVERY_S = 60        # journalctl'a ozet satiri
RECONNECT_S = 5
