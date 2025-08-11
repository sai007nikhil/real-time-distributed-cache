# Build stage
FROM ubuntu:22.04 AS builder

# Install build dependencies
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    wget \
    curl \
    pkg-config \
    && rm -rf /var/lib/apt/lists/*

# Set working directory
WORKDIR /app

# Copy source code
COPY CMakeLists.txt vcpkg.json ./
COPY src/ ./src/
COPY include/ ./include/
COPY tests/ ./tests/

# Build the application
RUN mkdir build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF && \
    make -j$(nproc)

# Runtime stage
FROM ubuntu:22.04

# Install runtime dependencies
RUN apt-get update && apt-get install -y \
    libstdc++6 \
    && rm -rf /var/lib/apt/lists/*

# Create non-root user
RUN useradd -m -s /bin/bash distcache

# Copy binary from builder
COPY --from=builder /app/build/distcache /usr/local/bin/distcache

# Create data directory
RUN mkdir -p /var/lib/distcache && \
    chown distcache:distcache /var/lib/distcache

# Switch to non-root user
USER distcache

# Expose Redis protocol port
EXPOSE 6379

# Expose gRPC port (for future use)
EXPOSE 50051

# Expose metrics port (for future use)
EXPOSE 9090

# Set working directory
WORKDIR /var/lib/distcache

# Default command
CMD ["distcache"]