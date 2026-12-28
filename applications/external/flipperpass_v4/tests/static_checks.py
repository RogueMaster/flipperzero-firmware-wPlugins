from pathlib import Path

root = Path(__file__).resolve().parents[1]
text = "\n".join(
    p.read_text(errors="ignore")
    for p in root.rglob("*")
    if p.suffix in {".c", ".h", ".fam"}
)
assert "FP_DEMO_BUILD" not in text
assert "accepts any non-empty master" not in text
assert "#define FP_FVLT2_HEADER_SIZE 512u" in text
assert "furi_hal_crypto_gcm_decrypt_and_verify" in text
assert "furi_hal_crypto_enclave_load_key" in text
print("static checks: OK")
