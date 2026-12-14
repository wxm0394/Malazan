import asyncio
import os
import shutil
import uuid

from fastapi import BackgroundTasks, FastAPI, File, HTTPException, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse

from app.epub_processor import process_epub

app = FastAPI(title="Smart English Reader SaaS API (Export Mode)")

allowed_origins = [
    origin.strip()
    for origin in os.getenv("CORS_ORIGINS", "http://localhost:5173,http://127.0.0.1:5173").split(",")
    if origin.strip()
]

app.add_middleware(
    CORSMiddleware,
    allow_origins=allowed_origins,
    allow_credentials=False,
    allow_methods=["GET", "POST"],
    allow_headers=["*"],
)

UPLOAD_DIR = "uploads"
OUTPUT_DIR = "outputs"
os.makedirs(UPLOAD_DIR, exist_ok=True)
os.makedirs(OUTPUT_DIR, exist_ok=True)


def _cleanup_files(*paths: str) -> None:
    for path in paths:
        if path and os.path.exists(path):
            try:
                os.remove(path)
            except OSError:
                pass


@app.get("/")
def read_root():
    return {"status": "ok", "message": "Smart Reader Export API is running"}


@app.post("/api/upload")
async def upload_file(background_tasks: BackgroundTasks, file: UploadFile = File(...)):
    """
    Receives an EPUB file, processes it off the event loop, streams the annotated
    EPUB back, and removes temporary files via BackgroundTasks.
    """
    raw_name = os.path.basename(file.filename or "")
    if not raw_name or not raw_name.lower().endswith(".epub"):
        raise HTTPException(status_code=400, detail="Only .epub files are supported.")

    job_id = str(uuid.uuid4())
    stem = raw_name[:-5]
    input_path = os.path.join(UPLOAD_DIR, f"{job_id}_{raw_name}")
    output_filename = f"{stem}_annotated.epub"
    output_path = os.path.join(OUTPUT_DIR, f"{job_id}_{output_filename}")

    try:
        with open(input_path, "wb") as buffer:
            shutil.copyfileobj(file.file, buffer)

        await asyncio.to_thread(process_epub, input_path, output_path)
    except HTTPException:
        _cleanup_files(input_path, output_path)
        raise
    except Exception as exc:
        _cleanup_files(input_path, output_path)
        raise HTTPException(status_code=500, detail=f"Failed to process EPUB: {exc}") from exc

    background_tasks.add_task(_cleanup_files, input_path, output_path)
    return FileResponse(
        path=output_path,
        filename=output_filename,
        media_type="application/epub+zip",
        background=background_tasks,
    )


if __name__ == "__main__":
    import uvicorn

    uvicorn.run(app, host="0.0.0.0", port=8000)
