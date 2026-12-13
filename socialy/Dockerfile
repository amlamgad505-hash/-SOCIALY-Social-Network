
FROM ubuntu:24.04

RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    libsqlite3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . .

RUN bash build.sh

ENV PORT=8080

EXPOSE 8080

CMD ["sh", "-c", "./build/socialy_server --port ${PORT:-8080} --data /app/data --demo"]
