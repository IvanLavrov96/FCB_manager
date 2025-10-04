from pathlib import Path
path = Path("FCB_generator.c")
text = path.read_text()
text = text.replace("            return false; \\\r\n        } \\\r\n    } while (0)", "            FCB_error_handler(FCB_ERROR_INIT_NULL_PTR); \\\r\n            return false; \\\r\n        } \\\r\n    } while (0)", 1)
path.write_text(text)
