# Use Rocky Linux 9 base image
FROM rockylinux:9.2

# Metadata
LABEL maintainer="richidubey@gatech.edu"
LABEL description="Docker image for deploying Milvus server on Rocky Linux 9"

# Set environment variables
ENV DEBIAN_FRONTEND=noninteractive

# Install development tools and dependencies
RUN dnf -y update && \
    dnf -y groupinstall "Development Tools" && \
    dnf -y install \
        git \
        gcc \
        gcc-c++ \
        cmake \
        make \
        wget \
        unzip \
        tar \
        which \
        openssl-devel \
        jq 
RUN dnf -y install \ 
        # doxygen \
        # lcov \
        clang \
        clang-tools-extra \
        python3 \
        python3-pip \
        # curl \
        sudo \
        vim \
    && dnf clean all

     # Dependencies for Milvus server
RUN dnf install -y numactl-libs \
python3 \
python3-pip \
sudo \
vim 

RUN wget https://github.com/milvus-io/milvus/releases/download/v2.3.11/milvus-2.3.11-1.el9.x86_64.rpm && \
    dnf -y install ./milvus-*.rpm && \
    rm ./milvus-*.rpm

# Expose Milvus ports (adjust as needed)
EXPOSE 19530
EXPOSE 19121 
EXPOSE 9091  

# Create directories required by Milvus
RUN mkdir -p /var/lib/milvus/db /var/lib/milvus/logs /var/lib/milvus/wal

# CMD ["milvus", "run", "standalone"]

CMD ["/bin/bash", "-c", "milvus run standalone"]


# CMD ["/bin/bash"]
