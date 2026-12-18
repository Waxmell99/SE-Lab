FROM coursejudge/cc:debian13 AS builder

WORKDIR /src
COPY CMakeLists.txt ./
COPY include/ ./include/
COPY src/ ./src/
COPY third_party/ ./third_party/

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build --target secondhand_server --parallel 1

FROM debian:trixie-slim

WORKDIR /app
RUN useradd --create-home --shell /usr/sbin/nologin appuser \
    && mkdir -p /data \
    && chown appuser:appuser /data

COPY --from=builder /src/build/secondhand_server /app/secondhand_server

USER appuser
ENV DATA_DIR=/data
ENV HOST=0.0.0.0
ENV PORT=8080
EXPOSE 8080

CMD ["/app/secondhand_server"]
